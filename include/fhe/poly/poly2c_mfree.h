//-*-c++-*-
//=============================================================================
//
// Copyright (c) Ant Group Co., Ltd
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//=============================================================================

#ifndef FHE_POLY_POLY2C_MFREE_H
#define FHE_POLY_POLY2C_MFREE_H

#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "air/base/analyze_ctx.h"
#include "air/core/opcode.h"
#include "fhe/ckks/ckks_opcode.h"
#include "fhe/core/lower_ctx.h"
#include "fhe/poly/opcode.h"

namespace fhe {

namespace poly {

//! @brief Utility to help insert Free_poly
class MFREE_UTIL {
public:
  MFREE_UTIL(air::base::STMT_PTR pos, const fhe::core::LOWER_CTX& lower_ctx)
      : _pos(pos), _lower_ctx(lower_ctx) {
    AIR_ASSERT(pos != air::base::Null_ptr);
  }

  template <typename VAR_TYPE>
  void Insert_mfree(VAR_TYPE var) {
    air::base::TYPE_PTR type = var->Type();
    if (type->Is_array()) {
      Gen_free_array(var);
    } else if (_lower_ctx.Is_poly_type(var->Type_id())) {
      // A scalar POLYNOMIAL var (e.g. an extended-basis poly from the
      // mdown-sinking pass) is freed directly at last use, so a later
      // Init_poly_by_opnd re-allocates at the right level instead of
      // reusing a stale wrong-level buffer.
      Append_free_stmt(Gen_ld(var));
    } else if (type->Is_record()) {
      Gen_free_record(var);
    } else {
      AIR_ASSERT(false);
    }
  }

private:
  template <typename VAR_TYPE>
  void Gen_free_array(VAR_TYPE var) {
    AIR_ASSERT(var->Type()->Is_array());
    air::base::ARRAY_TYPE_PTR type = var->Type()->Cast_to_arr();
    AIR_ASSERT(type->Dim() == 1);
    Append_free_stmt(Gen_ld(var));
  }

  template <typename VAR_TYPE>
  void Gen_free_record(VAR_TYPE var) {
    AIR_ASSERT(var->Type()->Is_record());
    air::base::FIELD_ITER fld_iter = var->Type()->Cast_to_rec()->Begin();
    air::base::FIELD_ITER fld_end  = var->Type()->Cast_to_rec()->End();
    for (; fld_iter != fld_end; ++fld_iter) {
      Append_free_stmt(Gen_ldf(var, *fld_iter));
    }
  }

  void Append_free_stmt(air::base::NODE_PTR var) {
    AIR_ASSERT(var->Opcode() == air::core::OPC_LD ||
               var->Opcode() == air::core::OPC_LDP ||
               var->Opcode() == air::core::OPC_LDF ||
               var->Opcode() == air::core::OPC_LDPF);
    air::base::STMT_PTR stmt =
        Container()->New_cust_stmt(fhe::poly::OPC_FREE, Spos());
    stmt->Node()->Set_child(0, var);
    air::base::STMT_LIST list(_pos->Parent_node());
    list.Append(_pos, stmt);
  }

  air::base::NODE_PTR Gen_ld(air::base::ADDR_DATUM_PTR var) {
    return Container()->New_ld(var, Spos());
  }

  air::base::NODE_PTR Gen_ld(air::base::PREG_PTR var) {
    return Container()->New_ldp(var, Spos());
  }

  air::base::NODE_PTR Gen_ldf(air::base::ADDR_DATUM_PTR var,
                              air::base::FIELD_PTR      fld) {
    return Container()->New_ldf(var, fld, Spos());
  }

  air::base::NODE_PTR Gen_ldf(air::base::PREG_PTR  var,
                              air::base::FIELD_PTR fld) {
    return Container()->New_ldpf(var, fld, Spos());
  }

  air::base::CONTAINER* Container() { return _pos->Container(); }
  air::base::SPOS       Spos() { return _pos->Spos(); }

  air::base::STMT_PTR         _pos;
  const fhe::core::LOWER_CTX& _lower_ctx;
};

//! @brief Pass to analyze and insert Free_poly
class MFREE_PASS {
public:
  MFREE_PASS(const fhe::core::LOWER_CTX& ctx) : _lower_ctx(ctx) {}

  void Perform(air::base::NODE_PTR body);

  template <typename VAR_TYPE>
  bool Need_mfree(VAR_TYPE var) {
    auto& var_set = Var_set(var);
    if (var_set.find(var->Id().Value()) == var_set.end()) {
      var_set.insert(var->Id().Value());
      return true;
    }
    return false;
  }

  template <typename VAR_TYPE>
  void Mark_var_freed(VAR_TYPE var) {
    auto& var_set = Var_set(var);
    var_set.insert(var->Id().Value());
  }

  template <typename VAR_TYPE>
  void Mark_borrowed(VAR_TYPE var) {
    auto& var_set = Borrowed_var_set(var);
    var_set.insert(var->Id().Value());
    Mark_var_freed(var);
  }

  template <typename VAR_TYPE>
  bool Is_borrowed(VAR_TYPE var) const {
    const auto& var_set = Borrowed_var_set(var);
    return var_set.find(var->Id().Value()) != var_set.end();
  }

  //! @brief Record that `alias` borrows from the cipher array `base`.
  //!        Additive: an alias assigned from several arrays keeps all bases.
  void Record_alias(air::base::ADDR_DATUM_PTR alias,
                    air::base::ADDR_DATUM_PTR base) {
    auto& bases = _alias_base[alias->Id().Value()];
    for (air::base::ADDR_DATUM_PTR recorded : bases) {
      if (recorded == base) return;
    }
    bases.push_back(base);
  }

  //! @brief Array bases recorded for `alias`, or nullptr if none.
  const std::vector<air::base::ADDR_DATUM_PTR>* Alias_bases(
      air::base::ADDR_DATUM_PTR alias) const {
    auto it = _alias_base.find(alias->Id().Value());
    return it == _alias_base.end() ? nullptr : &it->second;
  }
  const std::vector<air::base::ADDR_DATUM_PTR>* Alias_bases(
      air::base::PREG_PTR) const {
    return nullptr;
  }

  //! @brief Whether `base` can take an array free: a one-dimensional cipher
  //!        array in the alias's own function scope (Gen_free_array asserts
  //!        Dim() == 1, and Free_ciph_poly frees cipher elements only).
  //!        Other owners are frozen instead.
  bool Is_safe_array_base(air::base::ADDR_DATUM_PTR alias,
                          air::base::ADDR_DATUM_PTR base) const {
    if (base == air::base::Null_ptr || !base->Type()->Is_array()) return false;
    air::base::ARRAY_TYPE_PTR arr = base->Type()->Cast_to_arr();
    if (arr->Dim() != 1) return false;
    if (!_lower_ctx.Is_cipher_type(arr->Elem_type()->Id())) return false;
    air::base::FUNC_SCOPE* alias_scope = alias->Defining_func_scope();
    return alias_scope != nullptr && alias_scope == base->Defining_func_scope();
  }

  bool Type_need_mfree(air::base::TYPE_PTR type) {
    if (type->Is_array()) {
      // A POLYNOMIAL[] var (e.g. the stack Swk temporaries of the inline
      // keyswitch pipeline) is a SHALLOW COPY of global key storage — its
      // elements own no data and must not be freed (Free_polys would even
      // free() the stack head). Only cipher/cipher3/plain element arrays
      // are freed (Free_ciph_poly).
      air::base::TYPE_PTR elem_type = type->Cast_to_arr()->Elem_type();
      return _lower_ctx.Is_cipher_type(elem_type->Id()) ||
             _lower_ctx.Is_cipher3_type(elem_type->Id()) ||
             _lower_ctx.Is_plain_type(elem_type->Id());
    }
    return _lower_ctx.Is_plain_type(type->Id()) ||
           _lower_ctx.Is_cipher_type(type->Id()) ||
           _lower_ctx.Is_cipher3_type(type->Id()) ||
           // scalar POLYNOMIAL vars (extended-basis polys from the
           // mdown-sinking pass) are freed at their last use
           _lower_ctx.Is_poly_type(type->Id());
  }

  const fhe::core::LOWER_CTX& Lower_ctx() const { return _lower_ctx; }

private:
  MFREE_PASS(const MFREE_PASS&)            = delete;
  MFREE_PASS& operator=(const MFREE_PASS&) = delete;

  std::unordered_set<uint32_t>& Var_set(air::base::ADDR_DATUM_PTR var) {
    return _sym_set;
  }
  std::unordered_set<uint32_t>& Var_set(air::base::PREG_PTR var) {
    return _preg_set;
  }
  const std::unordered_set<uint32_t>& Borrowed_var_set(
      air::base::ADDR_DATUM_PTR) const {
    return _borrowed_sym_set;
  }
  const std::unordered_set<uint32_t>& Borrowed_var_set(
      air::base::PREG_PTR) const {
    return _borrowed_preg_set;
  }
  std::unordered_set<uint32_t>& Borrowed_var_set(air::base::ADDR_DATUM_PTR) {
    return _borrowed_sym_set;
  }
  std::unordered_set<uint32_t>& Borrowed_var_set(air::base::PREG_PTR) {
    return _borrowed_preg_set;
  }

  const fhe::core::LOWER_CTX&  _lower_ctx;
  std::unordered_set<uint32_t> _sym_set;
  std::unordered_set<uint32_t> _preg_set;
  std::unordered_set<uint32_t> _borrowed_sym_set;
  std::unordered_set<uint32_t> _borrowed_preg_set;
  // alias variable id -> one-dimensional cipher arrays it borrows from
  std::unordered_map<uint32_t, std::vector<air::base::ADDR_DATUM_PTR>>
      _alias_base;
};

//! @brief Context to forward traverse IR tree
//!  - mark variables won't be freed
//!  - free return from Rotate in the same block (may be inside a loop)
class MFREE_FWD_CTX : public air::base::ANALYZE_CTX {
public:
  //! @brief Construct a new MFREE_FWD_CTX object
  MFREE_FWD_CTX(MFREE_PASS& pass) : _pass(pass) {}

  template <typename RETV, typename VISITOR>
  RETV Handle_node(VISITOR* visitor, air::base::NODE_PTR node) {
    air::base::NODE_PTR stmt_node = node;
    if (stmt_node != air::base::Null_ptr && stmt_node->Is_root()) {
      stmt_node = stmt_node->Stmt()->Node();
    }
    air::base::NODE_PTR rhs =
        (stmt_node != air::base::Null_ptr && stmt_node->Num_child() >= 1)
            ? stmt_node->Child(0)
            : air::base::Null_ptr;
    if (stmt_node != air::base::Null_ptr &&
        stmt_node->Opcode() == air::core::OPC_ST &&
        stmt_node->Num_child() >= 1) {
      if (rhs != air::base::Null_ptr &&
          rhs->Domain() == fhe::ckks::CKKS_DOMAIN::ID &&
          rhs->Operator() == fhe::ckks::CKKS_OPERATOR::ENCODE) {
        const uint32_t* cache_attr =
            rhs->Attr<uint32_t>(fhe::core::FHE_ATTR_KIND::ENCODE_CACHE);
        if (cache_attr != nullptr && *cache_attr != 0) {
          _pass.Mark_borrowed(stmt_node->Addr_datum());
        }
      }
      if (rhs != air::base::Null_ptr &&
          (rhs->Opcode() == fhe::poly::OPC_PK0_AT ||
           rhs->Opcode() == fhe::poly::OPC_PK1_AT)) {
        // `st x = pk0_at/pk1_at(swk, i)` lowers to Set_pk0/Set_pk1 — a
        // SHALLOW struct copy of switch-key (key-generator) storage. x owns
        // nothing; freeing it releases global key polys and double-frees at
        // context teardown (Free_ckks_key_generator). Same ownership class
        // as the Swk POLYNOMIAL[] arrays excluded in Type_need_mfree.
        _pass.Mark_borrowed(stmt_node->Addr_datum());
      }
    }
    if (stmt_node != air::base::Null_ptr &&
        stmt_node->Opcode() == air::core::OPC_ST &&
        rhs != air::base::Null_ptr && rhs->Opcode() == air::core::OPC_ILD &&
        rhs->Num_child() >= 1 && rhs->Child(0) != air::base::Null_ptr &&
        rhs->Child(0)->Opcode() == air::core::OPC_ARRAY &&
        rhs->Child(0)->Num_child() >= 1) {
      // `st x = ild(array(lda A, i))` lowers to a shallow struct copy: x
      // points into A's element storage and owns nothing. Record A as an
      // owner of x; the backward pass frees A after the last use of any
      // borrower.
      air::base::NODE_PTR       lda = rhs->Child(0)->Child(0);
      air::base::ADDR_DATUM_PTR lhs = stmt_node->Addr_datum();
      if (lda != air::base::Null_ptr && lda->Opcode() == air::core::OPC_LDA &&
          lhs != air::base::Null_ptr && _pass.Type_need_mfree(lhs->Type())) {
        _pass.Mark_borrowed(lhs);
        air::base::ADDR_DATUM_PTR base = lda->Addr_datum();
        if (_pass.Is_safe_array_base(lhs, base)) {
          _pass.Record_alias(lhs, base);
        } else if (base != air::base::Null_ptr &&
                   _pass.Type_need_mfree(base->Type())) {
          // Owner shape that cannot take an array free: freeze it.
          _pass.Mark_var_freed(base);
        }
      }
    } else if (stmt_node != air::base::Null_ptr &&
               stmt_node->Opcode() == air::core::OPC_CALL &&
               strcmp(stmt_node->Entry()->Name()->Char_str(), "Rotate") == 0 &&
               Parent(2) != air::base::Null_ptr) {
      // rotate return value should be freed in end of the same level
      // but if rotate is in top-level, still after last use
      AIR_ASSERT(stmt_node->Has_ret_var());
      air::base::PREG_PTR retv = stmt_node->Ret_preg();
      AIR_ASSERT(_pass.Type_need_mfree(retv->Type()));
      AIR_ASSERT(_pass.Need_mfree(retv));
      _pass.Mark_var_freed(retv);

      air::base::STMT_PTR pos = Find_insert_pos();
      AIR_ASSERT(pos != air::base::Null_ptr);

      MFREE_UTIL util(pos, _pass.Lower_ctx());
      util.Insert_mfree(retv);
    } else if (node->Is_do_loop()) {
      visitor->template Visit<RETV>(node->Body_blk());
    }
  }

  //! @brief Handle unknown domain node
  template <typename RETV, typename VISITOR>
  RETV Handle_unknown_domain(VISITOR* visitor, air::base::NODE_PTR node) {
    return Handle_node<RETV>(visitor, node);
  }

private:
  air::base::STMT_PTR Find_insert_pos() {
    air::base::NODE_PTR blk = Parent_block();
    AIR_ASSERT(blk != air::base::Null_ptr);
    air::base::STMT_LIST list(blk);
    AIR_ASSERT(!list.Is_empty());
    air::base::STMT_PTR pos = list.Last_stmt();
    if (pos->Node()->Opcode() == air::core::OPC_RET ||
        pos->Node()->Opcode() == air::core::OPC_RETV) {
      return pos->Prev();
    }
    return pos;
  }

  MFREE_PASS& _pass;
};  // MFREE_FWD_CTX

//! @brief Context to backward traverse IR tree and instrument free operator
class MFREE_BWD_CTX : public air::base::ANALYZE_CTX {
public:
  //! @brief Construct a new MFREE_BWD_CTX object
  MFREE_BWD_CTX(MFREE_PASS& pass) : _pass(pass) {}

  //! @biref Backword traverse the stmt list in block
  template <typename RETV, typename VISITOR>
  RETV Handle_block(VISITOR* visitor, air::base::NODE_PTR node) {
    AIR_ASSERT(node->Is_block());
    air::base::STMT_LIST list(node);
    if (list.Is_empty()) {
      return RETV();
    }
    air::base::STMT_PTR stmt = node->End_stmt();
    while (stmt->Has_prev()) {
      stmt = stmt->Prev();
      visitor->template Visit<RETV>(stmt->Node());
    }
    return RETV();
  }

  //! @brief Traverse the kids of the node to handle all variables
  template <typename RETV, typename VISITOR>
  RETV Handle_node(VISITOR* visitor, air::base::NODE_PTR node) {
    if (node->Has_sym()) {
      air::base::ADDR_DATUM_PTR var = node->Addr_datum();
      if (Is_escaped(var, node)) {
        // Don't free formals except in main, nor returned values. If a
        // borrower escapes, its owners do too: freeze them.
        _pass.Mark_var_freed(var);
        Freeze_bases(var);
      } else {
        Handle_variable(node, var);
      }
    } else if (node->Has_preg()) {
      if (Is_escaped(node->Preg(), node)) {
        _pass.Mark_var_freed(node->Preg());
      } else {
        Handle_variable(node, node->Preg());
      }
    }
    // Always descend: a statement may both let one variable escape and reach
    // the last use of another.
    for (uint32_t i = 0; i < node->Num_child(); ++i) {
      visitor->template Visit<RETV>(node->Child(i));
    }
    return RETV();
  }

  //! @brief Handle unknown domain node
  template <typename RETV, typename VISITOR>
  RETV Handle_unknown_domain(VISITOR* visitor, air::base::NODE_PTR node) {
    return Handle_node<RETV>(visitor, node);
  }

private:
  //! @brief True when `var` must never be freed at this use: a formal of a
  //!        non-entry function, or a value handed back through RETV.
  bool Is_escaped(air::base::ADDR_DATUM_PTR var,
                  air::base::NODE_PTR       use) const {
    bool is_entry =
        use->Func_scope()->Owning_func()->Entry_point()->Is_program_entry();
    air::base::NODE_PTR parent = Parent(1);
    return (!is_entry && var->Is_formal()) ||
           (parent != air::base::Null_ptr &&
            parent->Opcode() == air::core::OPC_RETV);
  }

  //! @brief A preg is a compiler temporary and never a formal, so the only
  //!        way it escapes is by being returned directly.
  bool Is_escaped(air::base::PREG_PTR var, air::base::NODE_PTR use) const {
    return Is_returned_value(use);
  }

  bool Is_returned_value(air::base::NODE_PTR use) const {
    air::base::NODE_PTR parent = Parent(1);
    return parent != air::base::Null_ptr &&
           parent->Opcode() == air::core::OPC_RETV;
  }

  //! @brief An escaping borrower keeps its owner arrays alive as well.
  template <typename VAR_TYPE>
  void Freeze_bases(VAR_TYPE var) {
    const std::vector<air::base::ADDR_DATUM_PTR>* bases =
        _pass.Alias_bases(var);
    if (bases == nullptr) {
      return;
    }
    for (air::base::ADDR_DATUM_PTR base : *bases) {
      if (base != air::base::Null_ptr) {
        _pass.Mark_var_freed(base);
      }
    }
  }

  //! @brief A use of a borrower keeps its owner arrays alive, so free them
  //!        after the borrower's last use. Runs backwards, so the first
  //!        use seen here is the last use in program order.
  template <typename VAR_TYPE>
  void Handle_borrow_use(air::base::NODE_PTR use, VAR_TYPE alias) {
    const std::vector<air::base::ADDR_DATUM_PTR>* bases =
        _pass.Alias_bases(alias);
    if (bases == nullptr) {
      return;
    }
    bool is_entry =
        use->Func_scope()->Owning_func()->Entry_point()->Is_program_entry();
    for (air::base::ADDR_DATUM_PTR base : *bases) {
      if (base == air::base::Null_ptr) {
        continue;
      }
      if (_pass.Is_borrowed(base)) {
        // The owner is itself a borrower: freeze it.
        _pass.Mark_var_freed(base);
        continue;
      }
      if (!_pass.Type_need_mfree(base->Type())) {
        continue;
      }
      if ((!is_entry && base->Is_formal()) || Is_returned_value(use)) {
        _pass.Mark_var_freed(base);
        continue;
      }
      if (!_pass.Need_mfree(base)) {
        continue;
      }
      air::base::STMT_PTR pos = Find_insert_pos();
      AIR_ASSERT(pos != air::base::Null_ptr);
      if (pos->Node()->Opcode() == air::core::OPC_RET ||
          pos->Node()->Opcode() == air::core::OPC_RETV) {
        _pass.Mark_var_freed(base);
        continue;
      }
      MFREE_UTIL(pos, _pass.Lower_ctx()).Insert_mfree(base);
    }
  }

  template <typename VAR_TYPE>
  void Handle_variable(air::base::NODE_PTR use, VAR_TYPE var) {
    if (_pass.Is_borrowed(var)) {
      Handle_borrow_use(use, var);
      return;
    }
    air::base::TYPE_PTR type = var->Type();
    if (_pass.Type_need_mfree(type) && _pass.Need_mfree(var)) {
      air::base::STMT_PTR pos = Find_insert_pos();
      AIR_ASSERT(pos != air::base::Null_ptr);
      MFREE_UTIL util(pos, _pass.Lower_ctx());
      util.Insert_mfree(var);
    }
  }

  air::base::STMT_PTR Find_insert_pos() {
    const auto& stack = Node_stack();
    for (auto it = stack.begin(); it != stack.end(); ++it) {
      if ((*it)->Is_block()) {
        continue;
      }
      AIR_ASSERT((*it)->Is_root());
      return (*it)->Stmt();
    }
    AIR_ASSERT(false);
    return air::base::Null_ptr;
  }

  MFREE_PASS& _pass;
};  // MFREE_BWD_CTX

}  // namespace poly

}  // namespace fhe

#endif  // FHE_POLY_POLY2C_MFREE_H
