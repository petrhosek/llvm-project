//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/self.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// All the self.h calls are normally inlined.  But in unoptimized code,
// they won't get defined with vague linkage because of the extern
// template declarations.  So these explicit instantiations here
// generate the external-linkage entry points for the library.

template class Self<ElfClass::k32>;
template class Self<ElfClass::k64>;

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL
