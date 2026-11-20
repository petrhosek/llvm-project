// RUN: %check_clang_tidy %s readability-identifier-naming %t -- \
// RUN:   -config="{CheckOptions: { \
// RUN:     readability-identifier-naming.FunctionCase: lower_case, \
// RUN:     readability-identifier-naming.TemplateParameterCase: CamelCase, \
// RUN:     readability-identifier-naming.VariableCase: lower_case \
// RUN:   }}"

void BadHookA() {}
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: invalid case style for function 'BadHookA' [readability-identifier-naming]
// CHECK-FIXES: void bad_hook_a() {}

void BadHookB() {}
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: invalid case style for function 'BadHookB' [readability-identifier-naming]
// CHECK-FIXES: void bad_hook_b() {}

template <void (*HookFn)()>
struct Invoker {
  static void invoke() {
    HookFn();
    // CHECK-FIXES: HookFn();
  }
};

extern int GlobalVal;
// CHECK-MESSAGES: :[[@LINE-1]]:12: warning: invalid case style for variable 'GlobalVal' [readability-identifier-naming]
// CHECK-FIXES: extern int global_val;

template <int &RefParam>
int read_ref() {
  return RefParam;
  // CHECK-FIXES: return RefParam;
}

int test_subst_nttp() {
  Invoker<BadHookA>::invoke();
  // CHECK-FIXES: Invoker<bad_hook_a>::invoke();
  Invoker<BadHookB>::invoke();
  // CHECK-FIXES: Invoker<bad_hook_b>::invoke();
  return read_ref<GlobalVal>();
  // CHECK-FIXES: return read_ref<global_val>();
}
