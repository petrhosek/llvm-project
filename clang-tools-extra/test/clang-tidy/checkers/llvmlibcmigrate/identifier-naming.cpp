// RUN: %check_clang_tidy -std=c++23 %s llvmlibcmigrate-identifier-naming %t
// RUN: %check_clang_tidy -std=c++23 -check-suffix=OPTS %s llvmlibcmigrate-identifier-naming %t -- \
// RUN:   -config="{CheckOptions: { \
// RUN:     llvmlibcmigrate-identifier-naming.StripConstantKPrefix: false, \
// RUN:     llvmlibcmigrate-identifier-naming.LeadingUnderscoreOnMemberCollision: false, \
// RUN:     llvmlibcmigrate-identifier-naming.RenameDependentTemplateUsages: false, \
// RUN:     llvmlibcmigrate-identifier-naming.ExtraFunctionMappings: 'LegacyAlloc=allocate_custom;LegacyFree=release_custom' \
// RUN:   }}" -- -DTEST_CUSTOM_OPTIONS

#ifndef TEST_CUSTOM_OPTIONS

#define EXISTING_MACRO 1

namespace test_naming {

// 1. Smart k-prefix stripping, digit preservation, and macro collision guard.
constexpr unsigned long kPageSize = 4096;
// CHECK-MESSAGES: :[[@LINE-1]]:25: warning: invalid case style for constexpr variable 'kPageSize' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: constexpr unsigned long PAGE_SIZE = 4096;

constexpr unsigned int k32 = 32;
// CHECK-MESSAGES: :[[@LINE-1]]:24: warning: invalid case style for constexpr variable 'k32' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: constexpr unsigned int K32 = 32;

constexpr unsigned int k2Lsb = 1;
// CHECK-MESSAGES: :[[@LINE-1]]:24: warning: invalid case style for constexpr variable 'k2Lsb' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: constexpr unsigned int K2_LSB = 1;

constexpr int kExistingMacro = 2;
// CHECK-MESSAGES: :[[@LINE-1]]:15: warning: invalid case style for constexpr variable 'kExistingMacro' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: constexpr int K_EXISTING_MACRO = 2;

// Enum constants are unconstrained in libc/.clang-tidy and must not be renamed.
enum class ElfClass {
  k32 = 1,
  k64 = 2,
};

// 2. Member trailing underscore vs getter collision (`size_` + `size()` -> `_size`).
class SpanView {
public:
  constexpr unsigned long size() const { return size_; }
  // CHECK-FIXES: constexpr unsigned long size() const { return _size; }

  constexpr unsigned long GetCapacity() const { return capacity_; }
  // CHECK-MESSAGES: :[[@LINE-1]]:27: warning: invalid case style for constexpr function 'GetCapacity' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: constexpr unsigned long get_capacity() const { return capacity; }

private:
  unsigned long size_ = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for member 'size_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: unsigned long _size = 0;

  unsigned long capacity_ = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for member 'capacity_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: unsigned long capacity = 0;
};

// 3. Factory & C++ keyword collisions (`New`->`create`, `Delete`->`destroy`,
// `Default`->`make_default`, `Signed`->`is_signed`, `UndefinedWeak`->`make_undefined_weak`).
struct BlockFactory {
  static BlockFactory New(int count);
  // CHECK-MESSAGES: :[[@LINE-1]]:23: warning: invalid case style for function 'New' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static BlockFactory create(int count);

  void Delete();
  // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: invalid case style for function 'Delete' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: void destroy();

  static BlockFactory Default();
  // CHECK-MESSAGES: :[[@LINE-1]]:23: warning: invalid case style for function 'Default' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static BlockFactory make_default();

  static constexpr bool Signed(unsigned char enc) { return enc != 0; }
  // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: invalid case style for constexpr function 'Signed' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static constexpr bool is_signed(unsigned char enc) { return enc != 0; }
};

template <class Module, typename TlsDescResolver>
struct ResolverDefinition {
  static constexpr ResolverDefinition UndefinedWeak(TlsDescResolver *resolver = nullptr) {
    // CHECK-MESSAGES: :[[@LINE-1]]:39: warning: invalid case style for constexpr function 'UndefinedWeak' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: static constexpr ResolverDefinition make_undefined_weak(TlsDescResolver *resolver = nullptr) {
    return {.tlsdesc_resolver_ = resolver};
    // CHECK-FIXES: return {.tlsdesc_resolver = resolver};
  }

  constexpr bool undefined_weak() const { return !symbol_; }
  // CHECK-FIXES: constexpr bool undefined_weak() const { return !_symbol; }

  constexpr const int *symbol() const { return symbol_; }
  // CHECK-FIXES: constexpr const int *symbol() const { return _symbol; }

  const int *symbol_ = nullptr;
  // CHECK-MESSAGES: :[[@LINE-1]]:14: warning: invalid case style for member 'symbol_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: const int *_symbol = nullptr;

  const Module *module_ = nullptr;
  // CHECK-MESSAGES: :[[@LINE-1]]:17: warning: invalid case style for member 'module_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: const Module *module = nullptr;

  TlsDescResolver *tlsdesc_resolver_ = nullptr;
  // CHECK-MESSAGES: :[[@LINE-1]]:20: warning: invalid case style for member 'tlsdesc_resolver_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: TlsDescResolver *tlsdesc_resolver = nullptr;
};

template <class Module, typename Resolver>
constexpr auto MakeResolver(const Module *mod, Resolver *res) {
  // CHECK-MESSAGES: :[[@LINE-1]]:16: warning: invalid case style for constexpr function 'MakeResolver' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: constexpr auto make_resolver(const Module *mod, Resolver *res) {
  using Definition = ResolverDefinition<Module, Resolver>;
  if (!mod)
    return Definition::UndefinedWeak(res);
    // CHECK-FIXES: return Definition::make_undefined_weak(res);
  return Definition{.symbol_ = nullptr, .module_ = mod, .tlsdesc_resolver_ = res};
  // CHECK-FIXES: return Definition{._symbol = nullptr, .module = mod, .tlsdesc_resolver = res};
}

// 4. C++20 concept & requires dependent member/static calls.
template <class T>
concept MmapperApi = requires(T mmapper, unsigned long size) {
  { mmapper.Reserve(size) };
  // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: invalid case style for function 'Reserve' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: { mmapper.reserve(size) };
  { T::Decode(size) };
  // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: invalid case style for function 'Decode' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: { T::decode(size) };
};

// 5. Callable static constexpr variable `Weak<Lock>::Call()` (Amendment 6).
template <typename T, T *Symbol>
struct WeakCall {
  constexpr void operator()() const {
    if (Symbol != nullptr)
      Symbol();
  }
};

template <auto *Symbol>
struct Weak {
  static constexpr WeakCall<void(), Symbol> Call{};
  // CHECK-MESSAGES: :[[@LINE-1]]:45: warning: invalid case style for constexpr variable 'Call' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static constexpr WeakCall<void(), Symbol> CALL{};
};

template <void (*Lock)(), void (*Unlock)()>
struct WeakLock {
  void lock() const { Weak<Lock>::Call(); }
  // CHECK-FIXES: void lock() const { Weak<Lock>::CALL(); }
  void unlock() const { Weak<Unlock>::Call(); }
  // CHECK-FIXES: void unlock() const { Weak<Unlock>::CALL(); }
};

// 6. UnresolvedUsingValueDecl & VarTemplatePartialSpecializationDecl.
template <bool Swap>
struct LayoutBase {
  static constexpr bool kSwap = Swap;
  // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: invalid case style for constexpr variable 'kSwap' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static constexpr bool SWAP = Swap;
};

template <typename T, bool Swap>
struct FieldWrapper {};

template <bool Swap>
struct Layout : LayoutBase<Swap> {
  using LayoutBase<Swap>::kSwap;
  // CHECK-MESSAGES: :[[@LINE-1]]:27: warning: invalid case style for constexpr variable 'kSwap' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: using LayoutBase<Swap>::SWAP;

  FieldWrapper<int, kSwap> field;
  // CHECK-FIXES: FieldWrapper<int, SWAP> field;

  template <typename T>
  static constexpr bool kIsLayout = false;
  // CHECK-MESSAGES: :[[@LINE-1]]:25: warning: invalid case style for constexpr variable 'kIsLayout' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static constexpr bool IS_LAYOUT = false;
};

template <bool Swap>
template <typename T>
constexpr bool Layout<Swap>::kIsLayout<FieldWrapper<T, Swap>> = true;
// CHECK-MESSAGES: :[[@LINE-1]]:30: warning: invalid case style for constexpr variable 'kIsLayout' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: constexpr bool Layout<Swap>::IS_LAYOUT<FieldWrapper<T, Swap>> = true;

// 7. C++23 explicit object parameter ("deducing this") & CRTP + local shadow.
template <class Decoded>
class LoadModule {
public:
  constexpr auto &decoded(this auto &self) {
    return self.decoded_;
    // CHECK-FIXES: return self._decoded;
  }

private:
  Decoded decoded_;
  // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: invalid case style for member 'decoded_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: Decoded _decoded;
};

template <class Derived>
struct ReportBase {
  bool CallDerived() {
    // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: invalid case style for function 'CallDerived' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: bool call_derived() {
    return static_cast<Derived *>(this)->Report();
    // CHECK-FIXES: return static_cast<Derived *>(this)->report();
  }
};

struct ConcreteReport : ReportBase<ConcreteReport> {
  bool Report() {
    // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: invalid case style for function 'Report' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: bool report() {
    auto report = []() { return true; };
    // CHECK-MESSAGES: :[[@LINE-1]]:10: warning: invalid case style for variable 'report' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: auto report_fn = []() { return true; };
    int default_ = 0;
    // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: invalid case style for variable 'default_' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: int default_val = 0;
    return report() && default_ == 0;
    // CHECK-FIXES: return report_fn() && default_val == 0;
  }
};

// 8. Exempted extern "C" ABI declarations.
extern "C" void _start();

extern "C" unsigned long StartLd(int argc);
// CHECK-MESSAGES: :[[@LINE-1]]:26: warning: preserving ABI symbol 'StartLd'; adding NOLINT comment [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: extern "C" unsigned long StartLd(int argc); // NOLINT(readability-identifier-naming)

// 9. Cross-TU ELF macro reservation, SubstNonTypeTemplateParmExpr safety, and
// member self-shadowing against method parameters / local auto initializers.
constexpr unsigned int kPnXnum = 0xffff;
// CHECK-MESSAGES: :[[@LINE-1]]:24: warning: invalid case style for constexpr variable 'kPnXnum' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: constexpr unsigned int K_PN_XNUM = 0xffff;

void MyHookA() {}
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: invalid case style for function 'MyHookA' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: void my_hook_a() {}

void MyHookB() {}
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: invalid case style for function 'MyHookB' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES: void my_hook_b() {}

template <void (*Hook)()>
struct HookInvoker {
  static void Invoke() { Hook(); }
  // CHECK-MESSAGES: :[[@LINE-1]]:15: warning: invalid case style for function 'Invoke' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: static void invoke() { Hook(); }
};

inline void UseHooks() {
  // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: invalid case style for function 'UseHooks' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: inline void use_hooks() {
  HookInvoker<MyHookA>::Invoke();
  // CHECK-FIXES: HookInvoker<my_hook_a>::invoke();
  HookInvoker<MyHookB>::Invoke();
  // CHECK-FIXES: HookInvoker<my_hook_b>::invoke();
}

class SelfShadowCheck {
public:
  void set_dynamic(int dynamic) { dynamic_ = dynamic; }
  // CHECK-FIXES: void set_dynamic(int dynamic) { _dynamic = dynamic; }

  int CheckLocal() const {
    // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: invalid case style for function 'CheckLocal' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: int check_local() const {
    if (auto it = it_)
      // CHECK-FIXES: if (auto it = _it)
      return it;
    return 0;
  }

private:
  int dynamic_ = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: invalid case style for member 'dynamic_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: int _dynamic = 0;

  int it_ = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: invalid case style for member 'it_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: int _it = 0;
};

template <class T>
class DynamicObserverTemplate;

template <class T>
class DynamicObserverTemplate {
public:
  void ObserveVal(T v) { symtab_ = v; }
  // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: invalid case style for function 'ObserveVal' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: void observe_val(T v) { _symtab = v; }

  template <class Memory>
  bool Finish(Memory &mem) {
    // CHECK-MESSAGES: :[[@LINE-1]]:8: warning: invalid case style for function 'Finish' [llvmlibcmigrate-identifier-naming]
    // CHECK-FIXES: bool finish(Memory &mem) {
    if (auto symtab = mem + symtab_)
      // CHECK-FIXES: if (auto symtab = mem + _symtab)
      return symtab != 0;
    return false;
  }

private:
  T symtab_ = 0;
  // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: invalid case style for member 'symtab_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: T _symtab = 0;
};

inline void InstantiateWithoutFinish() {
  // CHECK-MESSAGES: :[[@LINE-1]]:13: warning: invalid case style for function 'InstantiateWithoutFinish' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES: inline void instantiate_without_finish() {
  DynamicObserverTemplate<int> obs;
  obs.ObserveVal(42);
  // CHECK-FIXES: obs.observe_val(42);
}

} // namespace test_naming

#else // TEST_CUSTOM_OPTIONS

namespace test_custom_options {

constexpr unsigned long kPageSize = 4096;
// CHECK-MESSAGES-OPTS: :[[@LINE-1]]:25: warning: invalid case style for constexpr variable 'kPageSize' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES-OPTS: constexpr unsigned long K_PAGE_SIZE = 4096;

class CustomOptsBox {
public:
  int GetClass() const { return class_; }
  // CHECK-MESSAGES-OPTS: :[[@LINE-1]]:7: warning: invalid case style for function 'GetClass' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES-OPTS: int get_class() const { return class_val; }

private:
  int class_ = 0;
  // CHECK-MESSAGES-OPTS: :[[@LINE-1]]:7: warning: invalid case style for member 'class_' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES-OPTS: int class_val = 0;
};

template <class T>
void CallUnconstrained(T &obj) {
  // CHECK-MESSAGES-OPTS: :[[@LINE-1]]:6: warning: invalid case style for function 'CallUnconstrained' [llvmlibcmigrate-identifier-naming]
  // CHECK-FIXES-OPTS: void call_unconstrained(T &obj) {
  obj.DecodeValue();
  // CHECK-FIXES-OPTS: obj.DecodeValue();
}

void *LegacyAlloc(unsigned long n) { return nullptr; }
// CHECK-MESSAGES-OPTS: :[[@LINE-1]]:7: warning: invalid case style for function 'LegacyAlloc' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES-OPTS: void *allocate_custom(unsigned long n) { return nullptr; }

void LegacyFree(void *p) {}
// CHECK-MESSAGES-OPTS: :[[@LINE-1]]:6: warning: invalid case style for function 'LegacyFree' [llvmlibcmigrate-identifier-naming]
// CHECK-FIXES-OPTS: void release_custom(void *p) {}

} // namespace test_custom_options

#endif // TEST_CUSTOM_OPTIONS
