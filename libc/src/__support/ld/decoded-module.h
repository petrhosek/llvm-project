//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_DECODED_MODULE_H
#define LLVM_LIBC_SRC___SUPPORT_LD_DECODED_MODULE_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/elfldltl/load.h"
#include "src/__support/elfldltl/memory.h"
#include "src/__support/elfldltl/relocation.h"
#include "src/__support/elfldltl/soname.h"

#include "src/__support/CPP/bit.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/ranges.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/libc_assert.h"

#include "src/__support/ld/abi.h"
#include "src/__support/ld/load.h"
#include "src/__support/CPP/expected.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// The ld::DecodedModule template class provides a base class for a dynamic
// linker's internal data structure describing a module's ELF metadata.  This
// holds the ld::abi::Abi<...>::Module object that describes the module in the
// passive ABI, but also other information the only the dynamic linker itself
// needs.  It's parameterized by a container template for elfldltl::LoadInfo
// (see <lib/elfldltl/load.h> and <lib/elfldltl/container.h>).
//
// This base class intentionally describes only information that is extracted
// directly from the ELF file's contents; it does not include things like a
// runtime load address, TLS module ID assignment, or even the name by which
// the file was loaded (only any DT_SONAME that might be embedded in the ELF
// metadata itself).  This can be appropriate to use as the base class for
// objects describing a cached ELF file.
//
// See ld::LoadModule (below) for how DecodedModule can be used in a particular
// dynamic linking session.

// This template parameter indicates whether the ld::abi::Abi<...>::Module is
// stored directly (inline) in the ld::DecodedModule or is allocated
// separately.  For in-process dynamic linking, it's allocated separately to
// survive in the passive ABI after the LoadModule object is no longer needed.
// For other cases like out-of-process, that's not needed since publishing its
// data to the passive ABI requires separate work anyway.
enum class AbiModuleInline : bool { kNo, kYes };

// This template parameter indicates whether an elfldltl::RelocationInfo
// object is included.  For simple dynamic linking, the whole LoadModule
// object is ephemeral and discarded shortly after relocation is finished.
// For a zygote model, the LoadModule might be kept indefinitely after
// relocation to be used for repeated loading or symbol resolution.
enum class DecodedModuleRelocInfo : bool { kNo, kYes };

// This is used as a base class for all DecodedModule<...> instantiations just
// as a marker so they can be detected using std::is_base_of.
struct DecodedModuleBase {};

// This is satisfied by any pointer-like type that can be dereferenced with `*`
// to get to a (possibly const) ld::DecodedModule<...> or class derived from
// one.  That can be a plain pointer, a pointer to `const`, a smart pointer type
// of some kind, or even something like `std::optional`.
template <class T>
concept DecodedModulePointer = !cpp::derived_from<T, DecodedModuleBase> && requires(T& ptr) {
  requires cpp::derived_from<cpp::remove_reference_t<decltype(*ptr)>, DecodedModuleBase>;
};

// This is satisfied by the template parameter types ld::LoadModule accepts:
// either a (non-const) ld::DecodedModule<...> or class derived from one, or a
// DecodedModulePointer to one.
template <class T>
concept DecodedModuleStorage =
    !cpp::is_const_v<T> && (cpp::derived_from<T, DecodedModuleBase> || DecodedModulePointer<T>);

// These fixed limits on the number of PT_LOAD segments and the overall e_phnum
// are what the startup dynamic linker uses, so it's not unreasonable for any
// other implementation to impose the same limits since any ELF file that has
// more segments/phdrs would be unusable as an initial exec module.

// Usually there are fewer than five segments, so this seems like a reasonable
// upper bound to support.
LIBC_INLINE_VAR constexpr size_t MAX_SEGMENTS = 8;

// There can be quite a few metadata phdrs in addition to a PT_LOAD for each
// segment, so allow a fair few more.
LIBC_INLINE_VAR constexpr size_t MAX_PHDRS = 32;
static_assert(MAX_PHDRS > MAX_SEGMENTS);

template <class ElfLayout, template <typename> class SegmentContainer, AbiModuleInline InlineModule,
          DecodedModuleRelocInfo WithRelocInfo = DecodedModuleRelocInfo::kYes,
          template <class SegmentType> class SegmentWrapper = elfldltl::NoSegmentWrapper>
class DecodedModule : public DecodedModuleBase {
 public:
  using Elf = ElfLayout;
  using Addr = Elf::Addr;
  using size_type = Elf::size_type;
  using Module = abi::Abi<Elf>::Module;
  using TlsModule = abi::Abi<Elf>::TlsModule;
  using LoadInfo =
      elfldltl::LoadInfo<Elf, SegmentContainer, elfldltl::PhdrLoadPolicy::kBasic, SegmentWrapper>;
  using RelocationInfo = elfldltl::RelocationInfo<Elf>;
  using Soname = elfldltl::Soname<Elf>;
  using Ehdr = Elf::Ehdr;
  using Phdr = Elf::Phdr;
  using Dyn = Elf::Dyn;
  using Sym = Elf::Sym;

  // This is the return value that the <lib/elfldltl/resolve.h> Module API
  // requires for the Lookup method.
  using LookupResult = cpp::expected<const Sym*, bool>;

  static_assert(cpp::is_move_constructible_v<LoadInfo> || cpp::is_copy_constructible_v<LoadInfo>);

  static LIBC_INLINE_VAR constexpr bool MODULE_INLINE = InlineModule == AbiModuleInline::kYes;
  static LIBC_INLINE_VAR constexpr bool RELOC_INFO = WithRelocInfo == DecodedModuleRelocInfo::kYes;

  // Derived types might or might not be default-constructed.
  LIBC_INLINE constexpr DecodedModule() = default;

  // Derived types might or might not be copyable and/or movable, depending on
  // the SegmentContainer and SegmentWrapper semantics.
  LIBC_INLINE constexpr DecodedModule(const DecodedModule&) = default;
  LIBC_INLINE constexpr DecodedModule(DecodedModule&&) noexcept = default;
  LIBC_INLINE constexpr DecodedModule& operator=(const DecodedModule&) = default;
  LIBC_INLINE constexpr DecodedModule& operator=(DecodedModule&&) noexcept = default;

  // When a module has been actually decoded at all, this returns true.
  // In default-constructed state, module() cannot be called.  Once
  // HasModule() is true, then module() can be inspected and its
  // contains will be safe, but may be incomplete if decoding hit errors
  // but the Diagnostics object said to keep going.
  LIBC_INLINE constexpr bool has_module() const { return static_cast<bool>(_module); }

  // This should be used only after EmplaceModule or (successful) NewModule.
  LIBC_INLINE constexpr Module& module() {
    LIBC_ASSERT(_module);
    return *_module;
  }
  LIBC_INLINE constexpr const Module& module() const {
    LIBC_ASSERT(_module);
    return *_module;
  }

  // **NOTE:** Most methods below use module() and cannot be called unless
  // HasModule() returns true, i.e. after EmplaceModule / NewModule.

  LIBC_INLINE constexpr const auto& symbol_info() const { return module().symbols; }

  LIBC_INLINE constexpr LookupResult lookup(auto& diag, elfldltl::SymbolName& name) const {
    return cpp::ok(name.lookup(symbol_info()));
  }

  // This is the DT_SONAME in the file or empty if there was none (or if
  // decoding was incomplete).  This often matches the name by which the
  // module is known, but need not.  There may be no SONAME at all (normal for
  // an executable or loadable module rather than a shared library), or the
  // embedded SONAME is not the same as the lookup name (file name, usually)
  // used to get the file.
  LIBC_INLINE constexpr const Soname& soname() const { return module().soname; }

  // See <lib/elfldtl/load.h> for details; the LoadInfo provides information
  // on address layout.  This is used to map file segments into memory and/or
  // to convert memory addresses to file offsets.  The SegmentWrapper template
  // class may extend the load_info().segments() element types with holders of
  // segment data mapped or copied from the file (and maybe further prepared).
  LIBC_INLINE constexpr LoadInfo& load_info() { return _load_info; }
  LIBC_INLINE constexpr const LoadInfo& load_info() const { return _load_info; }

  // See <lib/elfldtl/relocation.h> for details; the RelocationInfo provides
  // information need by the <lib/elfldtl/link.h> layer to drive dynamic
  // linking of this module.  It doesn't need to be stored at all if a module
  // is being cached after relocation without concern for a separate dynamic
  // linking session reusing the same data.
  LIBC_INLINE constexpr RelocationInfo& reloc_info()
    requires RELOC_INFO
  {
    return _reloc_info;
  }
  LIBC_INLINE constexpr const RelocationInfo& reloc_info() const
    requires RELOC_INFO
  {
    return _reloc_info;
  }

  // This fills out module() and (if present) reloc_info() from the PT_DYNAMIC
  // data read via the Memory object.  Additional observers can be passed as
  // for ld::DecodeModuleDynamic, and the return value is the same as that.
  template <class Diagnostics, class Memory, class... Observers>
  LIBC_INLINE constexpr cpp::expected<cpp::span<const Dyn>, bool> decode_dynamic(
      Diagnostics& diag, Memory&& memory, const cpp::optional<Phdr>& dyn_phdr,
      Observers&&... observers) {
    auto decode = [&](auto&&... more) {
      return decode_module_dynamic<Elf>(module(), diag, memory, dyn_phdr,
                                      cpp::forward<Observers>(observers)...,
                                      cpp::forward<decltype(more)>(more)...);
    };
    if constexpr (RELOC_INFO) {
      return decode(elfldltl::DynamicRelocationInfoObserver(reloc_info()));
    } else {
      return decode();
    }
  }

  // Set up the Abi<>::TlsModule in tls_module() based on the PT_TLS segment.
  // The modid must be nonzero, but its only actual use is in the module() and
  // tls_module_id() values returned by this object.  In a derived object only
  // used as a pure cache of the ELF file's metadata, constant 1 is fine.
  template <class Diagnostics, class Memory>
  LIBC_INLINE constexpr bool set_tls(Diagnostics& diag, Memory& memory, size_type page_size,
                        const Phdr& tls_phdr, size_type modid) {
    using PhdrError = elfldltl::internal::PhdrError<elfldltl::ElfPhdrType::kTls>;

    LIBC_ASSERT(modid != 0);
    module().tls_modid = modid;

    size_type alignment = cpp::max<size_type>(tls_phdr.align, 1);
    if (!cpp::has_single_bit(alignment)) [[unlikely]] {
      if (!diag.format_error(PhdrError::BAD_ALIGNMENT)) {
        return false;
      }
    } else if (alignment > page_size) [[unlikely]] {
      if (!diag.format_error("PT_TLS has p_align ", alignment, " > system page size ", page_size)) {
        return false;
      }
      _tls_module.tls_alignment = page_size;
    } else {
      _tls_module.tls_alignment = alignment;
    }

    if (tls_phdr.filesz > tls_phdr.memsz) [[unlikely]] {
      if (!diag.format_error("PT_TLS header `p_filesz > p_memsz`")) {
        return false;
      }
    } else {
      _tls_module.tls_bss_size = tls_phdr.memsz - tls_phdr.filesz;
    }

    auto initial_data = memory.template read_array<cpp::byte>(tls_phdr.vaddr, tls_phdr.filesz);
    if (!initial_data) [[unlikely]] {
      return diag.format_error("PT_TLS has invalid p_vaddr", elfldltl::FileAddress{tls_phdr.vaddr},
                              " or p_filesz ", tls_phdr.filesz());
    }
    _tls_module.tls_initial_data = *initial_data;

    return true;
  }

  // This returns the TLS module ID assigned by SetTls, or zero if none is
  // set.  In a derived type representing a pure cache of the ELF file's
  // metadata, this is just a flag where nonzero indicates it has a PT_TLS.
  // In a derived type for a module in a specific dynamic linking session,
  // this is the ABI's meaning of TLS module ID at runtime.  In either case,
  // it's always nonzero if the module has a PT_TLS and zero if it doesn't.
  LIBC_INLINE constexpr size_type tls_module_id() const { return module().tls_modid; }

  // This should only be called after SetTls.
  LIBC_INLINE constexpr const TlsModule& tls_module() const {
    LIBC_ASSERT(tls_module_id() != 0);
    return _tls_module;
  }

  LIBC_INLINE constexpr void set_module(Module& module)
    requires(!MODULE_INLINE)
  {
    _module = &module;
  }

  // A derived class should wrap EmplaceModule and NewModule with calls to
  // SetAbiName passing the derived class's notion of primary name for the
  // module, so that the AbiModule representation always matches that name.
  LIBC_INLINE constexpr void set_abi_name(const Soname& name) {
    LIBC_ASSERT(_module);
    _module->link_map.name = name.c_str();
  }

  // In an instantiation with InlineModule=kYes, EmplaceModule(..) just
  // constructs Module{...}).  The modid is always required, though it need
  // not be meaningful.  In a derived type representing a pure cache of the
  // ELF file's metadta, it could be zero in every module.  In a derived type
  // representing a module in a specific dynamic linking scenario, it's useful
  // to assign the ld::abi::Abi::Module::symbolizer_modid value early and rely
  // on it corresponding to the module's order in the linking session's
  // "load-order" list of modules; this allows the index to serve as a means
  // of back-pointer from the module() object to a containing LoadModule sort
  // of object via reference to the session's primary module list.
  template <typename... Args>
    requires MODULE_INLINE
  LIBC_INLINE constexpr void emplace_module(uint32_t modid, Args&&... args) {
    LIBC_ASSERT(!_module);
    _module.emplace(cpp::forward<Args>(args)...);
    _module->symbolizer_modid = modid;
  }

  // In an instantiation with InlineModule=false, NewModule(a..., c...) does
  // new (a...) Module{c...}.  See above about the modid argument.  The last
  // argument in a... must be a fbl::AllocChecker that indicates whether `new`
  // succeeded.
  template <typename... Args>
    requires(!MODULE_INLINE)
  LIBC_INLINE constexpr void new_module(uint32_t modid, Args&&... args) {
    LIBC_ASSERT(!_module);
    _module = new (cpp::forward<Args>(args)...) Module;
    _module->symbolizer_modid = modid;
  }

  // This returns an observer that can be passed to DecodeDynamic to collect
  // DT_NEEDED entries into a container of size_type.  (Container can be
  // anything that meets the <lib/elfldltl/container.h> template API with a
  // value_type of size_type.)  This records just the offsets and so can be
  // used in the initial DecodeDynamic that also discovers DT_STRTAB et al.
  // The offsets can later be converted using ReifyNeeded (see below).
  template <class Container>
    requires cpp::same_as<typename Container::value_type, size_type>
  LIBC_INLINE static constexpr auto make_needed_observer(Container& needed_offsets) {
    return NeededObserver<Container>{needed_offsets};
  }

  // This turns a DT_NEEDED offset (as collected via MakeNeededObserver) into
  // its string from the DT_STRTAB, normalized as a Soname object.  It returns
  // failure for an invalid string table entry.  The error value is the "keep
  // going" result from the Diagnostics object.
  template <class Diagnostics>
  LIBC_INLINE constexpr cpp::expected<Soname, bool> reify_needed(Diagnostics& diag, size_type offset) {
    using namespace cpp::literals::string_view_literals;
    cpp::string_view name = this->symbol_info().string(offset);
    if (!name.empty()) [[likely]] {
      return cpp::ok(Soname{name});
    }
    const size_t strtab_size = this->symbol_info().strtab().size();
    if (offset < strtab_size) {
      return cpp::unexpected{diag.format_error(  //
          "DT_NEEDED has empty SONAME at DT_STRTAB offset "sv, offset)};
    }
    return cpp::unexpected{diag.format_error(  //
        "DT_NEEDED has DT_STRTAB offset "sv, offset, " with DT_STRSZ "sv, strtab_size)};
  }

  // This overload applies ReifyNeeded to each offset in a container of
  // size_type and returns a new container of Soname.  It's invoked e.g.
  // ```
  // std::optional needed_names =
  //     ReifyNeeded<elfldltl::StdContainer<std::vector>::Container>(
  //         diag, needed_offsets);
  // ```
  // A return of std::nullopt means the Diagnostics object returned false after
  // a bad entry was diagnosed, or there was an allocation failure.  If the
  // Diagnostics object returned true for a bad entry, that entry is just
  // omitted from the container it's success even with an empty container.
  template <template <typename> class Container, class Diagnostics,
            cpp::ranges::sized_range Offsets>
    requires cpp::same_as<cpp::ranges::range_value_t<Offsets>, size_type>
  LIBC_INLINE constexpr cpp::optional<Container<Soname>> reify_needed(Diagnostics& diag, Offsets&& offsets) {
    cpp::optional<Container<Soname>> needed{cpp::in_place};
    if (!needed->reserve(diag, NEEDED_FAIL, offsets.size())) [[unlikely]] {
      return cpp::nullopt;
    }
    for (size_type offset : offsets) {
      auto result = reify_needed(diag, offset);
      if (!result.has_value()) [[unlikely]] {
        if (result.error()) {
          // The Diagnostics object said to keep going, so just skip this one
          // entry and process all the rest.
          continue;
        }
        return cpp::nullopt;
      }
      if (!needed->push_back(diag, NEEDED_FAIL, result.value())) [[unlikely]] {
        return cpp::nullopt;
      }
    }
    return needed;
  }

 private:
  static LIBC_INLINE_VAR const constexpr cpp::string_view NEEDED_FAIL =  //
      "cannot collect DT_NEEDED entries";

  template <class Container>
  using NeededObserver = elfldltl::DynamicValueCollectionObserver<  //
      Elf, elfldltl::ElfDynTag::kNeeded, Container, NEEDED_FAIL>;

  using ModuleStorage =
      cpp::conditional_t<InlineModule == AbiModuleInline::kYes, cpp::optional<Module>, Module*>;

  struct Empty {};

  using RelocInfoStorage =
      cpp::conditional_t<WithRelocInfo == DecodedModuleRelocInfo::kYes, RelocationInfo, Empty>;

  ModuleStorage _module{};
  LoadInfo _load_info;
  [[no_unique_address]] RelocInfoStorage _reloc_info;
  TlsModule _tls_module;
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_DECODED_MODULE_H
