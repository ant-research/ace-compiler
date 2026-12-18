//-*-c++-*-
//=============================================================================
//
// Copyright (c) Ant Group Co., Ltd
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//=============================================================================
//! @brief Unit tests for the mfree ownership rules of POLY2C on
//! `st VAR = ild(array(lda A, i))`.
//!
//! The statement lowers to `var = A[i]`, a shallow struct copy (see
//! fhe/poly/ir2c_core.h Handle_st), so `var` borrows element storage of A:
//!   - `var` is never freed (Free_data would free a slot that A still uses),
//!   - A is freed once, after the last use of A or of any of its borrows.
//! `stp PREG = ild(...)` emits Copy_ciph instead, so the preg owns its data
//! and is still freed at its last use.

#include <cstring>

#include "air/base/container.h"
#include "air/base/meta_info.h"
#include "air/base/st.h"
#include "air/base/st_enum.h"
#include "air/core/opcode.h"
#include "fhe/ckks/ckks_gen.h"
#include "fhe/ckks/ckks_opcode.h"
#include "fhe/core/lower_ctx.h"
#include "fhe/poly/opcode.h"
#include "fhe/poly/poly2c_mfree.h"
#include "fhe/sihe/sihe_gen.h"
#include "gtest/gtest.h"

using namespace air::base;
using namespace fhe::core;

namespace fhe {
namespace poly {
namespace test {

namespace {

struct FREE_INFO {
  uint32_t _arr_cnt            = 0;   // OPC_FREE whose operand is `ld arr`
  uint32_t _alias_cnt          = 0;   // OPC_FREE whose operand is `ld v`
  uint32_t _preg_fld_cnt       = 0;   // OPC_FREE of a `p` field
  int32_t  _arr_pos            = -1;  // stmt index of the array free
  int32_t  _last_alias_use_pos = -1;
  int32_t  _last_arr_use_pos   = -1;
};

class TEST_POLY_FREE : public testing::Test {
protected:
  void SetUp() override {
    META_INFO::Remove_all();
    air::core::Register_core();
    fhe::ckks::Register_ckks_domain();
    fhe::poly::Register_polynomial();
    _glob = new GLOB_SCOPE(0, true);
    _spos = _glob->Unknown_simple_spos();
    fhe::sihe::SIHE_GEN(_glob, &_ctx).Register_sihe_types();
    fhe::ckks::CKKS_GEN(_glob, &_ctx).Register_ckks_types();
    _ciph_ty = _ctx.Get_cipher_type(_glob);
    _u32     = _glob->Prim_type(PRIMITIVE_TYPE::INT_U32);
  }

  void TearDown() override { META_INFO::Remove_all(); }

  GLOB_SCOPE* Glob() const { return _glob; }
  const SPOS& Spos() const { return _spos; }
  LOWER_CTX&  Ctx() { return _ctx; }
  TYPE_PTR    Ciph_ty() const { return _ciph_ty; }
  TYPE_PTR    U32_ty() const { return _u32; }

  FUNC_SCOPE* New_main() {
    const char*        name = "Main_graph";
    FUNC_PTR           func = Glob()->New_func(name, Spos());
    FUNC_SCOPE*        fs   = &Glob()->New_func_scope(func);
    SIGNATURE_TYPE_PTR sig  = Glob()->New_sig_type();
    Glob()->New_ret_param(Ciph_ty()->Id(), sig->Id());
    sig->Set_complete();
    Glob()->New_entry_point(sig, func, name, Spos());
    fs->Container().New_func_entry(Spos(), 0);
    func->Entry_point()->Set_program_entry();
    return fs;
  }

  TYPE_PTR New_ciph_arr(const char* name, uint32_t cnt) {
    return Glob()->New_arr_type(name, Ciph_ty(), {(int64_t)cnt}, Spos());
  }

  //! @brief `dst = arr[idx]` -- shallow copy, dst borrows arr's slot
  STMT_PTR Gen_borrow(CONTAINER* cntr, ADDR_DATUM_PTR dst, ADDR_DATUM_PTR arr,
                      uint32_t idx) {
    NODE_PTR ild = Gen_ild_elem(cntr, arr, idx);
    return cntr->New_st(ild, dst, Spos());
  }

  //! @brief `p = arr[idx]` -- Copy_ciph, p owns a private copy
  STMT_PTR Gen_deep_copy(CONTAINER* cntr, PREG_PTR p, ADDR_DATUM_PTR arr,
                         uint32_t idx) {
    NODE_PTR ild = Gen_ild_elem(cntr, arr, idx);
    return cntr->New_stp(ild, p, Spos());
  }

  NODE_PTR Gen_ild_elem(CONTAINER* cntr, ADDR_DATUM_PTR arr, uint32_t idx) {
    NODE_PTR lda   = cntr->New_lda(arr, POINTER_KIND::FLAT64, Spos());
    NODE_PTR array = cntr->New_array(lda, 1, Spos());
    cntr->Set_array_idx(array, 0, cntr->New_intconst(U32_ty(), idx, Spos()));
    return cntr->New_ild(array, Ciph_ty(), Spos());
  }

  //! @brief `dst = MulCC(a, b)`
  STMT_PTR Gen_mul(CONTAINER* cntr, ADDR_DATUM_PTR dst, NODE_PTR a,
                   NODE_PTR b) {
    NODE_PTR mul =
        cntr->New_bin_arith(fhe::ckks::OPC_MUL, Ciph_ty(), a, b, Spos());
    return cntr->New_st(mul, dst, Spos());
  }

  FREE_INFO Scan(STMT_LIST& sl, ADDR_DATUM_PTR arr, ADDR_DATUM_PTR alias,
                 PREG_PTR preg) {
    FREE_INFO info;
    int32_t   pos = 0;
    for (STMT_PTR stmt = sl.Begin_stmt(); stmt != sl.End_stmt();
         stmt          = stmt->Next(), ++pos) {
      NODE_PTR node = stmt->Node();
      if (node->Opcode() == fhe::poly::OPC_FREE) {
        NODE_PTR opnd = node->Child(0);
        if (opnd->Has_sym()) {
          ADDR_DATUM_PTR var = opnd->Addr_datum();
          if (var->Id() == arr->Id()) {
            info._arr_cnt++;
            info._arr_pos = pos;
          } else if (alias != air::base::Null_ptr && var->Id() == alias->Id()) {
            info._alias_cnt++;
          }
        } else if (preg != air::base::Null_ptr && opnd->Has_preg() &&
                   opnd->Preg()->Id() == preg->Id()) {
          info._preg_fld_cnt++;
        }
        continue;
      }
      // track last genuine use of the array / alias. The lhs of a definition
      // is not a use, so only the rhs child tree counts for st/stp/ist.
      bool is_def = node->Opcode() == air::core::OPC_ST ||
                    node->Opcode() == air::core::OPC_STP ||
                    node->Opcode() == air::core::OPC_IST;
      if (is_def ? Uses_child_tree(node, arr) : Uses_var(node, arr)) {
        info._last_arr_use_pos = pos;
      }
      if (is_def ? Uses_child_tree(node, alias) : Uses_var(node, alias)) {
        info._last_alias_use_pos = pos;
      }
    }
    return info;
  }

  bool Uses_child_tree(NODE_PTR node, ADDR_DATUM_PTR var) {
    if (var == air::base::Null_ptr) return false;
    for (uint32_t i = 0; i < node->Num_child(); ++i) {
      if (node->Child_id(i).Value() == air::base::Null_prim_id) continue;
      if (Uses_var(node->Child(i), var)) return true;
    }
    return false;
  }

  bool Uses_var(NODE_PTR node, ADDR_DATUM_PTR var) {
    if (var == air::base::Null_ptr) return false;
    if (node->Has_sym() && node->Addr_datum()->Id() == var->Id()) return true;
    return Uses_child_tree(node, var);
  }

private:
  GLOB_SCOPE* _glob;
  LOWER_CTX   _ctx;
  SPOS        _spos;
  TYPE_PTR    _ciph_ty;
  TYPE_PTR    _u32;
};

//! The extraction borrows A's slot: it must not be freed, and A must be freed
//! exactly once after the borrow's last use.
TEST_F(TEST_POLY_FREE, borrower_not_freed_owner_freed_after_last_use) {
  FUNC_SCOPE* fs    = New_main();
  CONTAINER*  cntr  = &fs->Container();
  STMT_LIST   sl    = cntr->Stmt_list();
  TYPE_PTR    arr_t = New_ciph_arr("cipher_arr", 4);

  ADDR_DATUM_PTR arr = fs->New_var(arr_t, "arr", Spos());
  ADDR_DATUM_PTR v   = fs->New_var(Ciph_ty(), "v", Spos());
  ADDR_DATUM_PTR c   = fs->New_var(Ciph_ty(), "c", Spos());
  sl.Append(Gen_borrow(cntr, v, arr, 1));
  sl.Append(Gen_mul(cntr, c, cntr->New_ld(v, Spos()), cntr->New_ld(v, Spos())));
  sl.Append(cntr->New_retv(cntr->New_ld(c, Spos()), Spos()));

  fhe::poly::MFREE_PASS mfree(Ctx());
  mfree.Perform(fs->Container().Stmt_list().Block_node());

  FREE_INFO info = Scan(sl, arr, v, air::base::Null_ptr);
  EXPECT_EQ(info._alias_cnt, 0u) << "borrowed extraction must not be freed";
  EXPECT_EQ(info._arr_cnt, 1u) << "array must be freed exactly once";
  EXPECT_GT(info._arr_pos, info._last_alias_use_pos)
      << "array free must follow the last use of its borrow";
}

//! The array's own direct use comes after the borrow's last use: the single
//! array free must sit after that direct use, not at the extraction.
TEST_F(TEST_POLY_FREE, owner_freed_after_later_direct_use) {
  FUNC_SCOPE* fs    = New_main();
  CONTAINER*  cntr  = &fs->Container();
  STMT_LIST   sl    = cntr->Stmt_list();
  TYPE_PTR    arr_t = New_ciph_arr("cipher_arr", 4);

  ADDR_DATUM_PTR arr = fs->New_var(arr_t, "arr", Spos());
  ADDR_DATUM_PTR v   = fs->New_var(Ciph_ty(), "v", Spos());
  ADDR_DATUM_PTR c   = fs->New_var(Ciph_ty(), "c", Spos());
  ADDR_DATUM_PTR x   = fs->New_var(Ciph_ty(), "x", Spos());
  sl.Append(Gen_borrow(cntr, v, arr, 1));
  sl.Append(Gen_mul(cntr, c, cntr->New_ld(v, Spos()), cntr->New_ld(v, Spos())));
  sl.Append(
      Gen_mul(cntr, x, cntr->New_ld(arr, Spos()), cntr->New_ld(arr, Spos())));
  sl.Append(cntr->New_retv(cntr->New_ld(x, Spos()), Spos()));

  fhe::poly::MFREE_PASS mfree(Ctx());
  mfree.Perform(fs->Container().Stmt_list().Block_node());

  FREE_INFO info = Scan(sl, arr, v, air::base::Null_ptr);
  EXPECT_EQ(info._alias_cnt, 0u) << "borrowed extraction must not be freed";
  EXPECT_EQ(info._arr_cnt, 1u) << "array must be freed exactly once";
  EXPECT_GT(info._arr_pos, info._last_arr_use_pos)
      << "array free must follow its last direct use";
  EXPECT_GT(info._arr_pos, info._last_alias_use_pos)
      << "array free must follow the last use of its borrow";
}

//! stp emits Copy_ciph, so the preg owns its data and is still freed at its
//! last use.
TEST_F(TEST_POLY_FREE, deep_copy_preg_freed) {
  FUNC_SCOPE* fs    = New_main();
  CONTAINER*  cntr  = &fs->Container();
  STMT_LIST   sl    = cntr->Stmt_list();
  TYPE_PTR    arr_t = New_ciph_arr("cipher_arr", 2);

  ADDR_DATUM_PTR arr = fs->New_var(arr_t, "arr", Spos());
  PREG_PTR       p   = fs->New_preg(Ciph_ty());
  ADDR_DATUM_PTR c   = fs->New_var(Ciph_ty(), "c", Spos());
  sl.Append(Gen_deep_copy(cntr, p, arr, 0));
  sl.Append(
      Gen_mul(cntr, c, cntr->New_ldp(p, Spos()), cntr->New_ldp(p, Spos())));
  sl.Append(cntr->New_retv(cntr->New_ld(c, Spos()), Spos()));

  fhe::poly::MFREE_PASS mfree(Ctx());
  mfree.Perform(fs->Container().Stmt_list().Block_node());

  FREE_INFO info = Scan(sl, arr, air::base::Null_ptr, p);
  EXPECT_EQ(info._preg_fld_cnt, 2u)
      << "deep-copied preg must be freed (one Free_data per poly field)";
  EXPECT_EQ(info._arr_cnt, 1u) << "array must be freed exactly once";
}

}  // namespace
}  // namespace test
}  // namespace poly
}  // namespace fhe