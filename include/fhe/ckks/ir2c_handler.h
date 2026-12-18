//-*-c++-*-
//=============================================================================
//
// Copyright (c) Ant Group Co., Ltd
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//=============================================================================

#ifndef FHE_CKKS_IR2C_HANDLER_H
#define FHE_CKKS_IR2C_HANDLER_H

#include <cstdint>
#include <string>

#include "air/base/container_decl.h"
#include "air/base/st_decl.h"
#include "air/base/st_type.h"
#include "fhe/ckks/ckks_opcode.h"
#include "fhe/ckks/invalid_handler.h"
#include "fhe/ckks/ir2c_ctx.h"
#include "nn/core/attr.h"
#include "nn/vector/vector_opcode.h"

namespace fhe {
namespace ckks {

class IR2C_HANDLER : public INVALID_HANDLER {
public:
  template <typename RETV, typename VISITOR>
  void Handle_add(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    if (ctx.Is_plain_type(node->Child(1)->Rtype_id())) {
      ctx << "Add_plain(&";
    } else if (ctx.Is_cipher_type(node->Child(1)->Rtype_id())) {
      ctx << "Add_ciph(&";
    } else {
      AIR_ASSERT(node->Child(1)->Rtype()->Is_prim());
      ctx << "Add_scalar(&";
    }
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(1));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_sub(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    if (ctx.Is_plain_type(node->Child(1)->Rtype_id())) {
      ctx << "Sub_plain(&";
    } else if (ctx.Is_cipher_type(node->Child(1)->Rtype_id()) ||
               ctx.Is_cipher3_type(node->Child(1)->Rtype_id())) {
      ctx << "Sub_ciph(&";
    } else if (node->Child(1)->Rtype()->Is_prim()) {
      ctx << "Sub_scalar(&";
    } else {
      // For other types (e.g., cipher3), treat as cipher sub
      ctx << "Sub_ciph(&";
    }
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(1));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_mul(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    if (ctx.Is_plain_type(node->Child(1)->Rtype_id())) {
      ctx << "Mul_plain(&";
    } else if (ctx.Is_cipher3_type(node->Child(1)->Rtype_id())) {
      ctx << "Mul_ciph(&";
    } else if (ctx.Is_cipher_type(node->Child(1)->Rtype_id())) {
      ctx << "Mul_ciph(&";
    } else {
      AIR_ASSERT(node->Child(1)->Rtype()->Is_prim());
      ctx << "Mul_scalar(&";
    }

    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(1));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_rotate(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Rotate_ciph(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(1));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_relin(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Relin(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_rescale(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Rescale_ciph(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_mod_switch(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Mod_switch(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_raise_mod(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Raise_mod(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(1));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_conjugate(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Conjugate_ciph(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_mul_mono(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    ctx << "Mul_mono_ciph(&";
    ctx.Emit_st_var(parent);
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ", ";
    visitor->template Visit<RETV>(node->Child(1));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_bootstrap(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    const uint32_t* mul_lev =
        node->Attr<uint32_t>(fhe::core::FHE_ATTR_KIND::LEVEL);
    const uint32_t* slot = node->Attr<uint32_t>(nn::core::ATTR::SLOT);
    if ((ctx.Provider() == core::PROVIDER::ANT) && ctx.Bts_explicit_slot()) {
      // ANT full-math path with explicit slot: emit Eval_bootstrap_ciph
      // which internally performs precom checks then calls Eval_bootstrap.
      ctx << "Eval_bootstrap_ciph(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", " << (mul_lev == nullptr ? 0 : *mul_lev);
      ctx << ", " << (slot == nullptr ? 0 : *slot) << ")";
    } else {
      // TODO Handle bts with target level.
      ctx << "Bootstrap(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", " << (mul_lev == nullptr ? 0 : *mul_lev);
      ctx << ", " << (slot == nullptr ? 0 : *slot) << ")";
    }
    if (!ctx._need_bts) {
      ctx._need_bts = true;
    }
  }

  template <typename RETV, typename VISITOR>
  void Handle_bootstrap_coeffs_to_slots(VISITOR*            visitor,
                                        air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    const uint32_t* slot = node->Attr<uint32_t>(nn::core::ATTR::SLOT);
    if (ctx.Provider() == core::PROVIDER::ANT) {
      ctx << "Eval_bootstrap_coeffs_to_slots_ciph(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", " << (slot == nullptr ? 0 : *slot) << ")";
    } else {
      ctx << "Bootstrap(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", 0)";
    }
    if (!ctx._need_bts) {
      ctx._need_bts = true;
    }
  }

  template <typename RETV, typename VISITOR>
  void Handle_bootstrap_eval_mod(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    const uint32_t* slot = node->Attr<uint32_t>(nn::core::ATTR::SLOT);
    if (ctx.Provider() == core::PROVIDER::ANT) {
      ctx << "Eval_bootstrap_eval_mod_ciph(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", " << (slot == nullptr ? 0 : *slot) << ")";
    } else {
      ctx << "Bootstrap(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", 0)";
    }
    if (!ctx._need_bts) {
      ctx._need_bts = true;
    }
  }

  template <typename RETV, typename VISITOR>
  void Handle_bootstrap_slots_to_coeffs(VISITOR*            visitor,
                                        air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    const uint32_t* slot = node->Attr<uint32_t>(nn::core::ATTR::SLOT);
    if (ctx.Provider() == core::PROVIDER::ANT) {
      ctx << "Eval_bootstrap_slots_to_coeffs_ciph(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", " << (slot == nullptr ? 0 : *slot) << ")";
    } else {
      ctx << "Bootstrap(&";
      ctx.Emit_st_var(parent);
      ctx << ", ";
      visitor->template Visit<RETV>(node->Child(0));
      ctx << ", 0)";
    }
    if (!ctx._need_bts) {
      ctx._need_bts = true;
    }
  }

  template <typename RETV, typename VISITOR>
  void Handle_free(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX& ctx      = visitor->Context();
    uint64_t  elem_cnt = 0;
    if (node->Child(0)->Opcode() == air::core::OPC_LD &&
        node->Child(0)->Addr_datum()->Type()->Is_array()) {
      elem_cnt =
          node->Child(0)->Addr_datum()->Type()->Cast_to_arr()->Elem_count();
    }
    if (ctx.Is_cipher_type(node->Child(0)->Rtype_id()) ||
        ctx.Is_cipher3_type(node->Child(0)->Rtype_id())) {
      ctx << "Free_cipher(";
    } else if (ctx.Is_plain_type(node->Child(0)->Rtype_id())) {
      ctx << "Free_plain(";
    } else {
      ctx << "Free_ciph_poly(";
    }
    visitor->template Visit<RETV>(node->Child(0));
    if (elem_cnt > 0) {
      ctx << ", " << elem_cnt;
    }
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_encode(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    AIR_ASSERT(parent != air::base::Null_ptr && parent->Is_st());
    if (ctx.Emit_data_file()) {
      ctx.template Emit_encode<RETV, VISITOR>(visitor, parent, node);
    } else {
      ctx.template Emit_runtime_encode<RETV, VISITOR>(visitor, parent, node);
      for (int i = 1; i < node->Num_child(); ++i) {
        // The extended-basis flag is the trailing operand; its arity is
        // provider-specific and handled after the loop.
        if (i == ENCODE_CHILD::EXT) {
          continue;
        }
        // Skip unset operand slots: NODE::Child() faults on a slot left at
        // Null_prim_id (Code_arena()->Find() is an unchecked _id_array[] read).
        if (node->Child_id(i).Value() == air::base::Null_prim_id) {
          continue;
        }
        ctx << ", ";
        visitor->template Visit<RETV>(node->Child(i));
      }
      ctx.template Emit_is_ext_operand<RETV, VISITOR>(visitor, node);
      ctx << ")";
    }
  }

  template <typename RETV, typename VISITOR>
  void Handle_level(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    if (parent->Is_st()) {
      ctx.Emit_st_var(parent);
      ctx << " = Level(";
    } else {
      ctx << "Level(";
    }
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ")";
  }

  template <typename RETV, typename VISITOR>
  void Handle_scale(VISITOR* visitor, air::base::NODE_PTR node) {
    IR2C_CTX&           ctx    = visitor->Context();
    air::base::NODE_PTR parent = ctx.Parent(1);

    if (parent->Is_st()) {
      ctx.Emit_st_var(parent);
      ctx << " = Sc_degree(";
    } else {
      ctx << "Sc_degree(";
    }
    visitor->template Visit<RETV>(node->Child(0));
    ctx << ")";
  }
};
}  // namespace ckks
}  // namespace fhe

#endif
