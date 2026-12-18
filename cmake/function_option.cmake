#=============================================================================
#
# Copyright (c) Ant Group Co., Ltd
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# Options are declared once in the top-level CMakeLists.txt.
#
# The old build_nn_with_src() / build_fhe_with_src() switches (and the
# AIR_INFRA_PROJECT / NN_ADDON_PROJECT sibling-directory paths) were removed:
# air, nn and fhe are now sub-directories of the same project and always built
# together in dependency order.
#
#=============================================================================