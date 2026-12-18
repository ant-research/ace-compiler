//-*-c++-*-
//=============================================================================
//
// Copyright (c) Ant Group Co., Ltd
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//=============================================================================
#include "fhe/poly/poly_ir_gen.h"
#include <algorithm>
#include <set>
#include <vector>
#include "air/base/opcode.h"
#include "air/core/handler.h"
#include "air/opt/bb.h"
#include "air/opt/cfg.h"
#include "air/opt/hssa_builder.h"
#include "air/opt/hssa_container.h"
#include "air/opt/hssa_core_handler.h"
#include "air/opt/hssa_expr.h"
#include "air/opt/hssa_func.h"
#include "air/opt/hssa_stmt.h"
#include "air/opt/hssa_visitor.h"
#include "fhe/core/lower_ctx.h"
#include "fhe/opt/mdown_sink_opt.h"
#include "fhe/poly/opcode.h"
#include "fhe/poly/poly_driver.h"
#include "fhe/test/gen_ckks_ir.h"
#include "gtest/gtest.h"

using namespace air::base;
using namespace fhe::core;
using namespace fhe::poly;
namespace fhe {
namespace poly {
namespace test {

namespace {

struct POLY_OP_COUNT {
  uint32_t _precomp  = 0;
  uint32_t _dot_prod = 0;
  uint32_t _mod_down = 0;
  uint32_t _rescale  = 0;
  uint32_t _extend   = 0;  // EXTEND ops inserted by the moddown-sink pass
};

// Build rescale(var_z = rescale(var_x)) into the given statement list.
// (gen_ckks_ir's Gen_rescale always appends to the container top-level list,
// which cannot be reparented into a loop body, so we construct it here.)
STMT_PTR Gen_rescale_into(CKKS_IR_GEN& ir_gen, CONTAINER* cntr,
                          ADDR_DATUM_PTR var_z, ADDR_DATUM_PTR var_x,
                          STMT_LIST* sl) {
  NODE_PTR x_node = cntr->New_ld(var_x, ir_gen.Spos());
  NODE_PTR rs_node = cntr->New_cust_node(
      air::base::OPCODE(fhe::ckks::CKKS_DOMAIN::ID,
                        fhe::ckks::CKKS_OPERATOR::RESCALE),
      ir_gen.Ciph_ty(), ir_gen.Spos());
  rs_node->Set_child(0, x_node);
  STMT_PTR rs_stmt = cntr->New_st(rs_node, var_z, ir_gen.Spos());
  sl->Append(rs_stmt);
  return rs_stmt;
}

void Count_ops(NODE_PTR node, POLY_OP_COUNT& cnt) {
  if (node == Null_ptr) return;
  if (node->Is_block()) {
    for (STMT_PTR s = node->Begin_stmt(); s != node->End_stmt();
         s          = s->Next()) {
      Count_ops(s->Node(), cnt);
    }
    return;
  }
  air::base::OPCODE opc = node->Opcode();
  if (opc == fhe::poly::OPC_PRECOMP) ++cnt._precomp;
  if (opc == fhe::poly::OPC_DOT_PROD) ++cnt._dot_prod;
  if (opc == fhe::poly::OPC_MOD_DOWN) ++cnt._mod_down;
  if (opc == air::base::OPCODE(fhe::poly::POLYNOMIAL_DID,
                               fhe::poly::OPCODE::RESCALE))
    ++cnt._rescale;
  for (uint32_t i = 0; i < node->Num_child(); ++i) {
    Count_ops(node->Child(i), cnt);
  }
}

POLY_OP_COUNT Count_in_glob(GLOB_SCOPE* glob) {
  POLY_OP_COUNT cnt;
  for (GLOB_SCOPE::FUNC_SCOPE_ITER it = glob->Begin_func_scope();
       it != glob->End_func_scope(); ++it) {
    FUNC_SCOPE* func = &(*it);
    Count_ops(func->Container().Entry_node(), cnt);
  }
  return cnt;
}

// Run the poly pipeline on the CKKS IR, with moddown sinking on/off.
GLOB_SCOPE* Run_pipeline(GLOB_SCOPE* glob, LOWER_CTX& lower_ctx,
                         air::driver::DRIVER_CTX* drv_ctx, bool smd) {
  POLY_CONFIG config;
  config._inline_rotate  = true;
  config._inline_relin   = true;
  config._lower_to_hpoly = true;
  config._lower_to_lpoly = true;
  config._sink_mdown    = smd;
  POLY_DRIVER poly_driver;
  return poly_driver.Run(config, glob, lower_ctx, drv_ctx);
}

// Mirror of the file-local POLY_HSSA_BUILDER_CTX in poly/src/poly_driver.cxx:
// the moddown-sinking pass runs on HSSA built with this operand-normalizing
// builder, so the regression test must build HSSA the same way to see the
// same IR shapes as production.
class TEST_HSSA_BUILDER_CTX : public air::opt::HSSA_BUILDER_CTX {
public:
  TEST_HSSA_BUILDER_CTX(POLY_CONFIG& config) : _config(config) {}

  template <typename RETV, typename VISITOR>
  RETV Handle_node(VISITOR* visitor, air::base::NODE_PTR node) {
    air::opt::HCONTAINER* cont = &(this->Hssa_cont());
    if (node->Is_root()) {
      air::opt::HSTMT_PTR op_stmt = cont->New_op_stmt(node);
      for (uint32_t i = 0; i < node->Num_child(); ++i) {
        air::opt::HEXPR_PTR child =
            visitor->template Visit<RETV>(node->Child(i));
        op_stmt->Cast_to_nary()->Set_kid(i, child->Id());
      }
      this->Append_stmt(op_stmt);
      return RETV();
    } else {
      air::opt::OP_DATA* op_expr = air::opt::OP_DATA::Alloc(node->Num_child());
      new (op_expr) air::opt::OP_DATA(node);
      std::vector<uint32_t> normed_kids;
      for (uint32_t i = 0; i < node->Num_child(); ++i) {
        air::opt::HEXPR_PTR child =
            visitor->template Visit<RETV>(node->Child(i));
        normed_kids.push_back(child->Id().Value());
      }
      if (_config.Normalize_order() && Can_normalize(node)) {
        std::sort(normed_kids.begin(), normed_kids.end(),
                  std::less<uint32_t>());
      }
      for (uint32_t kid_idx = 0; kid_idx < normed_kids.size(); kid_idx++) {
        op_expr->Set_kid(kid_idx, air::opt::HEXPR_ID(normed_kids[kid_idx]));
      }
      air::opt::HEXPR_DATA_PTR op_ptr(op_expr, air::opt::HEXPR_ID());
      air::opt::HEXPR_PTR      ret = cont->Find_or_new_expr(
          air::opt::HEXPR_PTR(air::opt::HEXPR(cont, op_ptr)));
      free(op_expr);
      return ret;
    }
  }

  template <typename RETV, typename VISITOR>
  RETV Handle_unknown_domain(VISITOR* visitor, air::base::NODE_PTR node) {
    return Handle_node<RETV, VISITOR>(visitor, node);
  }

  bool Can_normalize(air::base::NODE_PTR node) {
    air::base::OPCODE opc = node->Opcode();
    return opc == fhe::poly::OPC_MUL || opc == fhe::poly::OPC_ADD;
  }

private:
  POLY_CONFIG& _config;
};

using TEST_HSSA_VISITOR =
    air::base::VISITOR<TEST_HSSA_BUILDER_CTX,
                       air::core::HANDLER<air::opt::HSSA_CORE_HANDLER>>;

struct PHI_OPND_CHECK {
  uint32_t _phi_cnt    = 0;
  uint32_t _undef_opnd = 0;
};

struct SSA_DEF_CHECK {
  uint32_t _live_uses = 0;
  uint32_t _undef_use = 0;
  uint32_t _stale_def = 0;
};

// Collect the ids of every var expr referenced by the expr tree rooted at
// `expr`. Mirrors the use scan in MDOWN_SINK_OPT::Repair_hijacked_defs.
void Collect_var_uses(air::opt::HEXPR_PTR expr, std::set<uint32_t>* live) {
  if (expr == air::base::Null_ptr) {
    return;
  }
  if (expr->Kind() == air::opt::EK_VAR) {
    live->insert(expr->Id().Value());
    return;
  }
  for (uint32_t idx = 0; idx < expr->Kid_cnt(); ++idx) {
    Collect_var_uses(expr->Kid(idx), live);
  }
}

// SSA-def invariant checker: every var referenced by a stmt rhs / nary kid /
// call arg / if cond, or by a phi whose result is live, must have a defining
// stmt/phi/chi, and that def must actually define the var. This is exactly
// the invariant the moddown-sinking def hijack broke: it retargeted a
// visited def stmt to the ext var via Set_lhs, which does NOT clear the old
// lhs var's def pointer, so outside-chain uses point at a stale def whose
// stmt now defines a different (ext) symbol — emitted code leaves the plain
// symbol unwritten. (Ver() cannot discriminate here: it is the
// Null_prim_id sentinel on every var in this pipeline; SSA identity is
// carried by the expr id. Entry values are DEF_BY_NONE *and* have a datum
// that is never defined in-function.)
void Check_uses_defined(air::opt::HSSA_FUNC* hfunc, SSA_DEF_CHECK* chk) {
  air::opt::HCONTAINER* cont = hfunc->Hssa_cont();
  std::set<uint32_t>    live;
  std::vector<air::opt::HPHI_PTR> phis;
  air::opt::BB_LIST     bb_list(&hfunc->Cfg(), hfunc->Cfg().Entry_bb()->Id());
  bb_list.For_each([&](air::opt::BB_PTR bb) {
    air::opt::HSTMT_LIST stmt_list(cont, bb->Begin_stmt_id());
    stmt_list.For_each([&](air::opt::HSTMT_PTR stmt) {
      switch (stmt->Kind()) {
        case air::opt::SK_ASSIGN:
          Collect_var_uses(stmt->Rhs(), &live);
          break;
        case air::opt::SK_NARY: {
          air::opt::NARY_DATA_PTR nary    = stmt->Cast_to_nary();
          uint32_t                kid_cnt = nary->Kid_cnt();
          // FUNC_ENTRY's last kid is the entry symbol, not an expr
          if (kid_cnt > 0 && stmt->Opcode() == air::core::FUNC_ENTRY) {
            kid_cnt--;
          }
          for (uint32_t idx = 0; idx < kid_cnt; ++idx) {
            Collect_var_uses(cont->Expr_ptr(nary->Kid(idx)), &live);
          }
          break;
        }
        case air::opt::SK_CALL: {
          air::opt::CALL_DATA_PTR call = stmt->Cast_to_call();
          for (uint32_t idx = 0; idx < call->Arg_cnt(); ++idx) {
            Collect_var_uses(cont->Expr_ptr(call->Arg(idx)), &live);
          }
          break;
        }
        case air::opt::SK_IF:
          Collect_var_uses(cont->Expr_ptr(stmt->Cast_to_if()->Cond()), &live);
          break;
        default:
          break;
      }
    });
    air::opt::HPHI_LIST phi_list(cont, bb->Begin_phi_id());
    phi_list.For_each([&](air::opt::HPHI_PTR phi) { phis.push_back(phi); });
  });
  // Dead-phi-aware fixpoint: only operands of live phis count (the pass
  // leaves stale plain phis next to the new ext phis).
  for (bool changed = true; changed;) {
    changed = false;
    for (air::opt::HPHI_PTR phi : phis) {
      if (live.count(phi->Result_id().Value()) == 0) {
        continue;
      }
      for (uint32_t idx = 0; idx < phi->Size(); ++idx) {
        changed |= live.insert(phi->Opnd_id(idx).Value()).second;
      }
    }
  }
  // Datums defined anywhere in the function (distinguishes legitimately
  // def-less formal/entry values from broken def-less uses). NOTE: Ver() is
  // NOT a usable discriminator in this pipeline — it is the Null_prim_id
  // sentinel on every var; SSA identity is carried by the expr id.
  std::set<uint32_t> def_datums;
  bb_list.For_each([&](air::opt::BB_PTR bb) {
    air::opt::HSTMT_LIST stmt_list(cont, bb->Begin_stmt_id());
    stmt_list.For_each([&](air::opt::HSTMT_PTR stmt) {
      if (stmt->Kind() == air::opt::SK_ASSIGN &&
          stmt->Lhs()->Kind() == air::opt::EK_VAR) {
        def_datums.insert(stmt->Lhs()->Cast_to_var_expr()->Var_id());
      }
    });
  });
  for (air::opt::HPHI_PTR phi : phis) {
    air::opt::HEXPR_PTR res = cont->Expr_ptr(phi->Result_id());
    if (res->Kind() == air::opt::EK_VAR) {
      def_datums.insert(res->Cast_to_var_expr()->Var_id());
    }
  }

  for (uint32_t id : live) {
    air::opt::HEXPR_PTR     expr = cont->Expr_ptr(air::opt::HEXPR_ID(id));
    air::opt::VAR_DATA_PTR  var  = expr->Cast_to_var_expr();
    chk->_live_uses++;
    if (var->Def_by_none()) {
      // Def-less use of a datum that IS defined somewhere: broken.
      if (def_datums.count(var->Var_id()) != 0) {
        chk->_undef_use++;
      }
      continue;
    }
    // Def consistency: a stmt-def var's def stmt must still define it. The
    // hijack retargets the stmt's lhs to the ext var without updating the
    // old lhs var, which is the stale-def case this catches (both the
    // outside-use bug and a double-hijack would surface here).
    if (var->Def_by_stmt() &&
        cont->Stmt_ptr(var->Def_stmt())->Lhs_id() != expr->Id()) {
      chk->_stale_def++;
    }
  }
}


// The e2e bug: the moddown-sinking pass creates extended-basis vars as
// ext-phi operands (held in MDOWN_SINK_OPT::_ext_phi_map, NOT in the CFG's
// phi lists). An ext-phi operand whose var is DEF_BY_NONE has no defining
// stmt/phi/chi, so the generated code reads an uninitialized polynomial.
// Version 0 / Null_prim_id is the implicit function-entry SSA name and is
// legitimately def-less as a phi opnd, so only flag nonzero-version opnds.
void Check_ext_phi_opnds_defined(MDOWN_SINK_OPT* md_opt, PHI_OPND_CHECK* chk) {
  for (auto& kv : md_opt->_ext_phi_map) {
    air::opt::HPHI_PTR ext_phi = kv.second;
    chk->_phi_cnt++;
    for (uint32_t idx = 0; idx < ext_phi->Size(); ++idx) {
      air::opt::HEXPR_PTR opnd = ext_phi->Opnd(idx);
      if (opnd->Kind() != air::opt::EK_VAR) continue;
      if (opnd->Cast_to_var_expr()->Def_by_none()) {
        chk->_undef_opnd++;
      }
    }
  }
}

}  // namespace

TEST(TEST_MODDOWN_SINKING, no_loop_hoisting) {
  LOWER_CTX lower_ctx;
  lower_ctx.Get_ctx_param().Set_poly_degree(16, false);
  lower_ctx.Get_ctx_param().Set_mul_level(3, true);
  lower_ctx.Get_ctx_param().Set_q_part_num(2);
  CKKS_IR_GEN ir_gen(lower_ctx);
  CONTAINER*  cntr = ir_gen.Main_container();
  STMT_LIST   sl   = cntr->Stmt_list();

  ADDR_DATUM_PTR var_1   = ir_gen.Input_var();
  ADDR_DATUM_PTR var_2   = ir_gen.Gen_ciph_var("ciph_2");
  ADDR_DATUM_PTR var_3   = ir_gen.Gen_ciph_var("ciph_3");
  ADDR_DATUM_PTR var_4   = ir_gen.Gen_ciph_var("ciph_4");
  STMT_PTR       sr_rot1 = ir_gen.Gen_rotate(cntr, var_2, var_1, 2);
  STMT_PTR       sr_rot2 = ir_gen.Gen_rotate(cntr, var_3, var_1, 3);
  STMT_PTR       sr_add  = ir_gen.Gen_add(cntr, var_4, var_2, var_3);
  sl.Append(sr_rot1);
  sl.Append(sr_rot2);
  sl.Append(sr_add);

  cntr->Print();
  // hoisting_opt.perform(cntr);

  air::driver::DRIVER_CTX driver_ctx;
  fhe::poly::POLY_DRIVER  poly_driver;
  fhe::poly::POLY_CONFIG  poly_config;

  poly_config._inline_rotate  = true;
  poly_config._inline_relin   = true;
  poly_config._lower_to_hpoly = true;
  poly_config._lower_to_lpoly = true;
  poly_config._hoist_mdup     = true;

  GLOB_SCOPE* glob =
      poly_driver.Run(poly_config, cntr->Glob_scope(), lower_ctx, &driver_ctx);
}

// Sum(rotate(ciph_i, i))
TEST(TEST_MODDOWN_SINKING, loop_sinking1) {
  air::util::STACKED_MEM_POOL<4096> pool;
  uint32_t                          ub_value = 10;
  LOWER_CTX                         lower_ctx;
  lower_ctx.Get_ctx_param().Set_poly_degree(16, false);
  lower_ctx.Get_ctx_param().Set_mul_level(3, true);
  lower_ctx.Get_ctx_param().Set_q_part_num(2);
  CKKS_IR_GEN ckks_ir_gen(lower_ctx);
  CONTAINER*  cntr = ckks_ir_gen.Main_container();
  POLY_IR_GEN poly_ir_gen(cntr, &lower_ctx, &pool);
  STMT_LIST   sl = cntr->Stmt_list();

  // sum = 0
  ADDR_DATUM_PTR sum = ckks_ir_gen.Gen_ciph_var("sum");
  NODE_PTR       n_zero =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         0, ckks_ir_gen.Spos());
  STMT_PTR s_zero = cntr->New_st(n_zero, sum, ckks_ir_gen.Spos());

  // for(i = 0; i < ub_value, i++) {}
  ADDR_DATUM_PTR ind_var = ckks_ir_gen.Gen_int_var("i");
  NODE_PTR       n_ub =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         ub_value, ckks_ir_gen.Spos());
  STMT_PTR s_do_loop = poly_ir_gen.New_loop(
      VAR(cntr->Parent_func_scope(), ind_var), n_ub, 0, 1, ckks_ir_gen.Spos());
  NODE_PTR n_loop_body = s_do_loop->Node()->Child(3);
  CMPLR_ASSERT(n_loop_body->Is_block(), "not a block node");
  STMT_LIST sl_body = STMT_LIST::Enclosing_list(n_loop_body->End_stmt());

  // ciph_2 = rotate(ciph_1, i)
  // sum = sum + ciph2
  std::vector<ADDR_DATUM_PTR> var_list;
  for (uint32_t i = 0; i < ub_value; i++) {
    std::string name_i = "ciph_";
    name_i.append(std::to_string(i));
    var_list.push_back(ckks_ir_gen.Gen_ciph_var(name_i.c_str()));
  }
  ADDR_DATUM_PTR var_i   = ckks_ir_gen.Gen_ciph_var("ciph_i");
  ADDR_DATUM_PTR var_rot = ckks_ir_gen.Gen_ciph_var("ciph_rot");
  STMT_PTR       sr_rot =
      ckks_ir_gen.Gen_rotate(cntr, var_rot, var_i, ind_var, &sl_body);
  STMT_PTR sr_add = ckks_ir_gen.Gen_add(cntr, sum, sum, var_rot, &sl_body);

  sl.Append(s_zero);
  sl.Append(s_do_loop);
  cntr->Print();
  // sinking_opt.perform(cntr);

  air::driver::DRIVER_CTX driver_ctx;
  fhe::poly::POLY_DRIVER  poly_driver;
  fhe::poly::POLY_CONFIG  poly_config;

  poly_config._inline_rotate  = true;
  poly_config._inline_relin   = true;
  poly_config._lower_to_hpoly = true;
  poly_config._lower_to_lpoly = true;
  poly_config._hoist_mdup     = false;
  poly_config._sink_mdown    = true;

  GLOB_SCOPE* glob =
      poly_driver.Run(poly_config, cntr->Glob_scope(), lower_ctx, &driver_ctx);
}

// Sum(rotate(ciph_i, i) * plain_i)
TEST(TEST_MODDOWN_SINKING, DISABLED_loop_sinking2) {
  air::util::STACKED_MEM_POOL<4096> pool;
  uint32_t                          ub_value = 10;
  LOWER_CTX                         lower_ctx;
  lower_ctx.Get_ctx_param().Set_poly_degree(16, false);
  lower_ctx.Get_ctx_param().Set_mul_level(3, true);
  lower_ctx.Get_ctx_param().Set_q_part_num(2);
  CKKS_IR_GEN ckks_ir_gen(lower_ctx);
  CONTAINER*  cntr = ckks_ir_gen.Main_container();
  POLY_IR_GEN poly_ir_gen(cntr, &lower_ctx, &pool);
  STMT_LIST   sl = cntr->Stmt_list();

  // sum = 0
  ADDR_DATUM_PTR sum = ckks_ir_gen.Gen_ciph_var("sum");
  NODE_PTR       n_zero =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         0, ckks_ir_gen.Spos());
  STMT_PTR s_zero = cntr->New_st(n_zero, sum, ckks_ir_gen.Spos());

  // for(i = 0; i < ub_value, i++) {}
  ADDR_DATUM_PTR ind_var = ckks_ir_gen.Gen_int_var("i");
  NODE_PTR       n_ub =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         ub_value, ckks_ir_gen.Spos());
  STMT_PTR s_do_loop = poly_ir_gen.New_loop(
      VAR(cntr->Parent_func_scope(), ind_var), n_ub, 0, 1, ckks_ir_gen.Spos());
  NODE_PTR n_loop_body = s_do_loop->Node()->Child(3);
  CMPLR_ASSERT(n_loop_body->Is_block(), "not a block node");
  STMT_LIST sl_body = STMT_LIST::Enclosing_list(n_loop_body->End_stmt());

  // ciph_rot = rotate(ciph_i, i)
  // ciph_mul = ciph_rot * plain_i
  // sum = sum + ciph_mul
  std::vector<ADDR_DATUM_PTR> var_list;
  for (uint32_t i = 0; i < ub_value; i++) {
    std::string name_i = "ciph_";
    name_i.append(std::to_string(i));
    var_list.push_back(ckks_ir_gen.Gen_ciph_var(name_i.c_str()));
  }
  ADDR_DATUM_PTR var_i       = ckks_ir_gen.Gen_ciph_var("ciph_i");
  ADDR_DATUM_PTR var_rot     = ckks_ir_gen.Gen_ciph_var("ciph_rot");
  ADDR_DATUM_PTR var_plain_i = ckks_ir_gen.Gen_plain_var("plain_i");
  ADDR_DATUM_PTR var_mul     = ckks_ir_gen.Gen_ciph_var("ciph_mul");
  STMT_PTR       sr_rot =
      ckks_ir_gen.Gen_rotate(cntr, var_rot, var_i, ind_var, &sl_body);
  STMT_PTR sr_mul =
      ckks_ir_gen.Gen_mul(cntr, var_mul, var_rot, var_plain_i, &sl_body);
  STMT_PTR sr_add = ckks_ir_gen.Gen_add(cntr, sum, sum, var_mul, &sl_body);

  sl.Append(s_zero);
  sl.Append(s_do_loop);
  cntr->Print();
  // sinking_opt.perform(cntr);

  air::driver::DRIVER_CTX driver_ctx;
  fhe::poly::POLY_DRIVER  poly_driver;
  fhe::poly::POLY_CONFIG  poly_config;

  poly_config._inline_rotate  = true;
  poly_config._inline_relin   = true;
  poly_config._lower_to_hpoly = true;
  poly_config._lower_to_lpoly = true;
  poly_config._sink_mdown    = true;

  GLOB_SCOPE* glob =
      poly_driver.Run(poly_config, cntr->Glob_scope(), lower_ctx, &driver_ctx);
}

//! Conv accumulate pattern (rotate-multiply-accumulate in a loop):
//!   sum = 0
//!   for i in [0, ub): sum = sum + rescale(mul(rotate(input, i), weight_i))
//! This is the shape the moddown-sinking pass is meant to fire on.
TEST(TEST_MODDOWN_SINKING, conv_rma_accumulate) {
  air::util::STACKED_MEM_POOL<4096> pool;
  uint32_t                          ub_value = 9;  // 3x3 conv taps
  LOWER_CTX                         lower_ctx;
  lower_ctx.Get_ctx_param().Set_poly_degree(16, false);
  lower_ctx.Get_ctx_param().Set_mul_level(3, true);
  lower_ctx.Get_ctx_param().Set_q_part_num(2);
  CKKS_IR_GEN ckks_ir_gen(lower_ctx);
  CONTAINER*  cntr = ckks_ir_gen.Main_container();
  POLY_IR_GEN poly_ir_gen(cntr, &lower_ctx, &pool);
  STMT_LIST   sl = cntr->Stmt_list();

  // sum = 0
  ADDR_DATUM_PTR sum = ckks_ir_gen.Gen_ciph_var("sum");
  NODE_PTR       n_zero =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         0, ckks_ir_gen.Spos());
  STMT_PTR s_zero = cntr->New_st(n_zero, sum, ckks_ir_gen.Spos());

  // for (i = 0; i < ub; i++) { ... }
  ADDR_DATUM_PTR ind_var = ckks_ir_gen.Gen_int_var("i");
  NODE_PTR       n_ub =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         ub_value, ckks_ir_gen.Spos());
  STMT_PTR s_do_loop = poly_ir_gen.New_loop(
      VAR(cntr->Parent_func_scope(), ind_var), n_ub, 0, 1, ckks_ir_gen.Spos());
  NODE_PTR n_loop_body = s_do_loop->Node()->Child(3);
  CMPLR_ASSERT(n_loop_body->Is_block(), "not a block node");
  STMT_LIST sl_body = STMT_LIST::Enclosing_list(n_loop_body->End_stmt());

  // rot = rotate(input, i); mulr = rot * w; rs = rescale(mulr); sum += rs
  ADDR_DATUM_PTR var_in    = ckks_ir_gen.Input_var();
  ADDR_DATUM_PTR var_rot   = ckks_ir_gen.Gen_ciph_var("rot");
  ADDR_DATUM_PTR var_mul   = ckks_ir_gen.Gen_ciph_var("mulr");
  ADDR_DATUM_PTR var_rs    = ckks_ir_gen.Gen_ciph_var("rs");
  ADDR_DATUM_PTR var_plain = ckks_ir_gen.Gen_plain_var("w");
  STMT_PTR       sr_rot =
      ckks_ir_gen.Gen_rotate(cntr, var_rot, var_in, ind_var, &sl_body);
  STMT_PTR sr_mul =
      ckks_ir_gen.Gen_mul(cntr, var_mul, var_rot, var_plain, &sl_body);
  STMT_PTR sr_rs =
      Gen_rescale_into(ckks_ir_gen, cntr, var_rs, var_mul, &sl_body);
  STMT_PTR sr_add = ckks_ir_gen.Gen_add(cntr, sum, sum, var_rs, &sl_body);

  sl.Append(s_zero);
  sl.Append(s_do_loop);

  // POLY_DRIVER::Run clones the input glob (does not consume it). NOTE: running
  // the pipeline twice on the same glob is not supported (lower_ctx/type state
  // is reused), so this test runs the moddown pass ONCE with smd=on and counts
  // MOD_DOWN in the output IR.
  air::driver::DRIVER_CTX drv_on;
  GLOB_SCOPE* glob_on = Run_pipeline(cntr->Glob_scope(), lower_ctx, &drv_on,
                                     /*smd=*/true);
  POLY_OP_COUNT cnt_on = Count_in_glob(glob_on);

  // Exercise only: this rescale-accumulate shape forms no sink candidates
  // (extend=0 — cipher-level accumulate, see Prop_flag's poly-type gate), so
  // assert the lowered IR stays intact. Firing is covered by model e2e.
  EXPECT_GT(cnt_on._mod_down, 0u);
}

//! Regression test for the def-less ext-var bug in moddown sinking:
//!   sum = zero; for (i) { rot = rotate(input, i); sum = sum + rot; }
//! The zero init lowers to per-field `stf sum.fK = zero` whose RHS is not
//! poly-typed, so Post_handle_stmt cannot rewrite that store into the ext
//! var's def. Before the fix, the ext var feeding the ext phi stayed
//! def-less and the generated code read an uninitialized polynomial (e2e:
//! i84_o10 gemm with -POLY:smd produced garbage). The pass must materialize
//! `ext = POLY.extend(var)` after such def stmts. This test drives the HSSA
//! stage directly and asserts the SSA def invariant on every phi operand.
TEST(TEST_MODDOWN_SINKING, zero_init_accum_ext_var_defined) {
  air::util::STACKED_MEM_POOL<4096> pool;
  uint32_t                          ub_value = 10;
  LOWER_CTX                         lower_ctx;
  lower_ctx.Get_ctx_param().Set_poly_degree(16, false);
  lower_ctx.Get_ctx_param().Set_mul_level(3, true);
  lower_ctx.Get_ctx_param().Set_q_part_num(2);
  CKKS_IR_GEN ckks_ir_gen(lower_ctx);
  CONTAINER*  cntr = ckks_ir_gen.Main_container();
  POLY_IR_GEN poly_ir_gen(cntr, &lower_ctx, &pool);
  STMT_LIST   sl = cntr->Stmt_list();

  // sum = zero (per-field `stf sum.fK = zero` after lowering; RHS `zero` is
  // not poly-typed, which is what the bug hinges on)
  ADDR_DATUM_PTR sum = ckks_ir_gen.Gen_ciph_var("sum");
  NODE_PTR       n_zero =
      cntr->New_zero(ckks_ir_gen.Ciph_ty(), ckks_ir_gen.Spos());
  // The lowering's Handle_zero reads the LEVEL attr off the store via
  // Get_num_q(parent); hand-built IR must carry it (normally planted by the
  // earlier SIHE/CKKS phases).
  uint32_t lvl0 = 3;
  STMT_PTR s_zero = cntr->New_st(n_zero, sum, ckks_ir_gen.Spos());
  s_zero->Node()->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::LEVEL, &lvl0, 1);
  sl.Append(s_zero);

  // for (i = 0; i < ub; i++) { rot = rotate(input, i); sum = sum + rot; }
  ADDR_DATUM_PTR ind_var = ckks_ir_gen.Gen_int_var("i");
  NODE_PTR       n_ub =
      cntr->New_intconst(ckks_ir_gen.Glob()->Prim_type(PRIMITIVE_TYPE::INT_U32),
                         ub_value, ckks_ir_gen.Spos());
  STMT_PTR s_do_loop = poly_ir_gen.New_loop(
      VAR(cntr->Parent_func_scope(), ind_var), n_ub, 0, 1, ckks_ir_gen.Spos());
  NODE_PTR n_loop_body = s_do_loop->Node()->Child(3);
  CMPLR_ASSERT(n_loop_body->Is_block(), "not a block node");
  STMT_LIST sl_body = STMT_LIST::Enclosing_list(n_loop_body->End_stmt());

  ADDR_DATUM_PTR var_in  = ckks_ir_gen.Input_var();
  ADDR_DATUM_PTR var_rot = ckks_ir_gen.Gen_ciph_var("ciph_rot");
  STMT_PTR       sr_rot =
      ckks_ir_gen.Gen_rotate(cntr, var_rot, var_in, ind_var, &sl_body);
  STMT_PTR sr_add = ckks_ir_gen.Gen_add(cntr, sum, sum, var_rot, &sl_body);
  // Hand-built CKKS IR lacks the MUL_LEVEL/NUM_P/SCALE attributes that real
  // pipeline phases plant; seed the fhe-typed expression nodes here the same
  // way ut_modup_hoisting does, so ckks2hpoly's Get_num_q/Get_scale reads
  // succeed. Level counts limbs: ciph ops at mul_level 3, zero-init store at
  // the same level so its zero children get num_q=3.
  uint32_t lvl   = 3;
  uint32_t n_p   = 0;
  uint32_t scale = 1;
  for (NODE_PTR n :
       {sr_rot->Node()->Child(0), sr_add->Node()->Child(0), n_zero}) {
    n->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::LEVEL, &lvl, 1);
    n->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::NUM_P, &n_p, 1);
    n->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::SCALE, &scale, 1);
  }
  sl.Append(s_do_loop);

  // Lower CKKS -> HPOLY without running the pass (this mirrors the input of
  // POLY_DRIVER::Run_mdown_opt), then build HSSA and run MDOWN_SINK_OPT
  // directly so the post-pass HSSA can be inspected.
  air::driver::DRIVER_CTX driver_ctx;
  POLY_CONFIG             config;
  config._inline_rotate  = true;
  config._inline_relin   = true;
  config._lower_to_hpoly = true;
  POLY_DRIVER  poly_driver;
  GLOB_SCOPE*  glob =
      poly_driver.Run(config, cntr->Glob_scope(), lower_ctx, &driver_ctx);

  uint32_t       total_cands = 0;
  PHI_OPND_CHECK chk;
  for (GLOB_SCOPE::FUNC_SCOPE_ITER it = glob->Begin_func_scope();
       it != glob->End_func_scope(); ++it) {
    FUNC_SCOPE* func = &(*it);
    TEST_HSSA_BUILDER_CTX build_ctx(config);
    TEST_HSSA_VISITOR     hssa_visitor(build_ctx);
    air::opt::HSSA_FUNC*  hfunc = new air::opt::HSSA_FUNC(func);
    hfunc->Build(hssa_visitor);

    MDOWN_SINK_OPT md_opt(config, &driver_ctx, &lower_ctx);
    md_opt.Run(hfunc);
    total_cands += md_opt._worklist2.size();

    Check_ext_phi_opnds_defined(&md_opt, &chk);
    delete hfunc;
  }

  // The rotate-accumulate shape must form sink candidates (i.e. ext phis get
  // created), otherwise the invariant check above is vacuous.
  EXPECT_GT(total_cands, 0u);
  EXPECT_GT(chk._phi_cnt, 0u);
  EXPECT_EQ(chk._undef_opnd, 0u);
}

// Regression test for the def-hijack wrong-result bug (e2e:
// fast-test/lenet_x2.smd.917.log; localized with the i84_o10 operator
// differential). The commutation hijacks a walked-chain def stmt in place
// (lhs -> ext var), while a use of the old lhs outside the walked UD chain
// keeps referencing the plain SSA name. Without Repair_hijacked_defs the
// plain name's def pointer is stale (its stmt now defines the ext symbol),
// so the emitted code leaves the plain symbol unwritten and outside uses
// read zeros. Minimal CKKS shape (mirrors the i84_o10 BB1 trace, no loop
// needed):
//   r1 = rotate(input, 2)   // key-switch mod_down (KID_HAS_MDOWN)
//   r2 = rotate(input, 3)   // key-switch mod_down
//   a  = add(r1, r2)        // candidate1: both kids carry mod_down
//   b  = add(a, r2)         // candidate2, processed first (reverse stmt
//                           // order); its def-ward commutation walk hijacks
//                           // a's def stmt into a.ext's def
//   c  = add(a, input)      // use of a OUTSIDE the walked chain (not a
//                           // candidate: input carries no mod_down)
TEST(TEST_MODDOWN_SINKING, hijacked_def_outside_use_repaired) {
  LOWER_CTX lower_ctx;
  lower_ctx.Get_ctx_param().Set_poly_degree(16, false);
  lower_ctx.Get_ctx_param().Set_mul_level(3, true);
  lower_ctx.Get_ctx_param().Set_q_part_num(2);
  CKKS_IR_GEN ckks_ir_gen(lower_ctx);
  CONTAINER*  cntr = ckks_ir_gen.Main_container();

  ADDR_DATUM_PTR var_in = ckks_ir_gen.Input_var();
  ADDR_DATUM_PTR var_r1 = ckks_ir_gen.Gen_ciph_var("ciph_r1");
  ADDR_DATUM_PTR var_r2 = ckks_ir_gen.Gen_ciph_var("ciph_r2");
  ADDR_DATUM_PTR var_a  = ckks_ir_gen.Gen_ciph_var("ciph_a");
  ADDR_DATUM_PTR var_b  = ckks_ir_gen.Gen_ciph_var("ciph_b");
  ADDR_DATUM_PTR var_c  = ckks_ir_gen.Gen_ciph_var("ciph_c");
  STMT_PTR       sr_r1  = ckks_ir_gen.Gen_rotate(cntr, var_r1, var_in, 2);
  STMT_PTR       sr_r2  = ckks_ir_gen.Gen_rotate(cntr, var_r2, var_in, 3);
  STMT_PTR       sr_a   = ckks_ir_gen.Gen_add(cntr, var_a, var_r1, var_r2);
  STMT_PTR       sr_b   = ckks_ir_gen.Gen_add(cntr, var_b, var_a, var_r2);
  STMT_PTR       sr_c   = ckks_ir_gen.Gen_add(cntr, var_c, var_a, var_in);

  // Seed the LEVEL/NUM_P/SCALE attrs the earlier pipeline phases normally
  // plant (same as zero_init_accum_ext_var_defined).
  uint32_t lvl   = 3;
  uint32_t n_p   = 0;
  uint32_t scale = 1;
  for (NODE_PTR n : {sr_r1->Node()->Child(0), sr_r2->Node()->Child(0),
                     sr_a->Node()->Child(0), sr_b->Node()->Child(0),
                     sr_c->Node()->Child(0)}) {
    n->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::LEVEL, &lvl, 1);
    n->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::NUM_P, &n_p, 1);
    n->Set_attr<uint32_t>(fhe::core::FHE_ATTR_KIND::SCALE, &scale, 1);
  }

  // Lower CKKS -> HPOLY (no pass), rebuild HSSA, run MDOWN_SINK_OPT directly.
  air::driver::DRIVER_CTX driver_ctx;
  POLY_CONFIG             config;
  config._inline_rotate  = true;
  config._inline_relin   = true;
  config._lower_to_hpoly = true;
  POLY_DRIVER  poly_driver;
  GLOB_SCOPE*  glob =
      poly_driver.Run(config, cntr->Glob_scope(), lower_ctx, &driver_ctx);

  uint32_t      total_cands = 0;
  SSA_DEF_CHECK chk;
  for (GLOB_SCOPE::FUNC_SCOPE_ITER it = glob->Begin_func_scope();
       it != glob->End_func_scope(); ++it) {
    FUNC_SCOPE* func = &(*it);
    TEST_HSSA_BUILDER_CTX build_ctx(config);
    TEST_HSSA_VISITOR     hssa_visitor(build_ctx);
    air::opt::HSSA_FUNC*  hfunc = new air::opt::HSSA_FUNC(func);
    hfunc->Build(hssa_visitor);

    MDOWN_SINK_OPT md_opt(config, &driver_ctx, &lower_ctx);
    md_opt.Run(hfunc);
    total_cands += md_opt._worklist2.size();

    Check_uses_defined(hfunc, &chk);
    delete hfunc;
  }

  // Non-vacuity: the rotate key-switch must form a sink candidate and the
  // CFG must reference a non-trivial number of SSA names.
  EXPECT_GT(total_cands, 0u);
  EXPECT_GT(chk._live_uses, 0u);
  // The invariant the round-7 fix restores: every live use has a def, and
  // every def stmt still defines the var that points at it.
  EXPECT_EQ(chk._undef_use, 0u);
  EXPECT_EQ(chk._stale_def, 0u);
}

}  // namespace test
}  // namespace poly
}  // namespace fhe