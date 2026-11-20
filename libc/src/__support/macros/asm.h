//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Portable GNU assembler helper macros for ELF function and object symbols.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_MACROS_ASM_H
#define LLVM_LIBC_SRC___SUPPORT_MACROS_ASM_H

#ifdef __ASSEMBLER__ // clang-format off

.macro _.progn first, rest:vararg
  \first
  .ifnb \rest
    _.progn \rest
  .endif
.endm

.macro _.scope name, scope
  .ifnb \scope
    .ifnc \scope, local
      .ifc \scope, weak
        .weak \name
      .else
        .globl \name
        .ifc \scope, global
#ifdef __ELF__
          .hidden \name
#endif
        .else
          .ifnc \scope, export
            .error "`scope` argument `\scope` not `local`, `global`, `export`, or `weak`"
          .endif
        .endif
      .endif
    .endif
  .endif
.endm

.macro .label name, scope=local, type=notype, value:vararg
#ifdef __ELF__
  .type \name, %\type
#endif
  _.scope \name, \scope
  .ifb \value
    \name\():
  .else
    \name = \value
  .endif
.endm

.macro .alias name, target, scope=global
  _.scope \name, \scope
  \name = \target
.endm

.macro _.entity.assert
.endm

.macro _.entity.reset purge=, text:vararg
  .ifnb \purge
    .purgem .end_function
    .purgem .end_object
  .endif
  .macro .end_function
    .error "unmatched .end_function directive \text"
  .endm
  .macro .end_object
    .error "unmatched .end_object directive \text"
  .endm
.endm
_.entity.reset

.macro _.entity.pushsection.function name, retain
#ifdef __ELF__
  .pushsection .text, "axG\retain", %progbits, \name
#else
  .text
#endif
.endm

.macro _.entity.pushsection.bss name, retain
#ifdef __ELF__
  .pushsection .bss.\name, "aw\retain", %nobits
#else
  .bss
#endif
.endm

.macro _.entity.pushsection.data name, retain
#ifdef __ELF__
  .pushsection .data.\name, "aw\retain", %progbits
#else
  .data
#endif
.endm

.macro _.entity.pushsection.relro name, retain
#ifdef __ELF__
  .pushsection .data.rel.ro.\name, "aw\retain", %progbits
#else
  .section .rdata, "dr"
#endif
.endm

.macro _.entity.pushsection.rodata name, retain
#ifdef __ELF__
  .pushsection .rodata.\name, "a\retain", %progbits
#else
  .section .rdata, "dr"
#endif
.endm

.macro _.entity.end entity, name, nosection, epilogue:vararg
  .purgem _.entity.assert
  .macro _.entity.assert
  .endm
  _.entity.reset purge
  .ifnb \epilogue
    _.progn \epilogue
  .endif
#ifdef __ELF__
  .size \name, . - \name
  .ifb \nosection
    .popsection
  .endif
#endif
.endm

.macro _.entity name, scope, align, nosection, retain, entity, type, epilogue:vararg
  _.entity.assert
  .purgem _.entity.assert
  .macro _.entity.assert
    .error "missing `.end_\entity` for `.\entity \name`"
  .endm
  _.entity.reset purge, inside definition of `.\entity \name`
  .purgem .end_\entity
  .macro .end_\entity
    _.entity.end \entity, \name, \nosection, \epilogue
  .endm
  .ifb \nosection
    .ifnb \retain
      .ifnc \retain,R
        .error "retain argument to \entity directive must be `R` or empty"
      .endif
    .endif
    _.entity.pushsection.\type \name, \retain
  .else
    .ifnc \nosection, nosection
      .error "nosection argument must be `nosection`"
    .endif
  .endif
  .ifnb \align
    .balign \align
  .endif
  .label \name, \scope, \entity
.endm

.macro _.function.cfi.start.abi
  .cfi_startproc
#ifdef __arm__
  .fnstart
#endif
.endm

.macro _.function.cfi.end.abi
#ifdef __arm__
  .fnend
#endif
  .cfi_endproc
.endm

.macro _.function.cfi.start.custom
  .cfi_startproc simple
#ifdef __arm__
  .fnstart
#endif
.endm

.macro _.function.cfi.end.custom
#ifdef __arm__
  .fnend
#endif
  .cfi_endproc
.endm

.macro _.function.cfi.start.none
.endm

.macro _.function.cfi.end.none
.endm

.macro .function name, scope=local, cfi=abi, align=, nosection=, retain=, callgraph=
  _.entity \name, \scope, \align, \nosection, \retain, function, function, _.function.cfi.end.\cfi
  _.function.cfi.start.\cfi
  .L._.function.entry = .
.endm

.macro .object name, type=data, scope=local, align=, nosection=, retain=
  _.entity \name, \scope, \align, \nosection, \retain, object, \type
.endm

.macro .llvm.stack_size frame_size_bytes:req, no_metadata=
  .ifb \no_metadata
#ifdef __ELF__
    .pushsection .stack_sizes, "?o", %progbits, .L._.function.entry
      .dc.a .L._.function.entry
      .uleb128 \frame_size_bytes
    .popsection
#endif
  .endif
.endm

#if defined(__aarch64__)

.macro .cfi.all_integer op
  .irp reg,x0,x1,x2,x3,x4,x5,x6,x7,x8,x9,x10,x11,x12,x13,x14,x15,x16,x17,x18,x19,x20,x21,x22,x23,x24,x25,x26,x27,x28,x29,x30,sp
    \op \reg
  .endr
.endm

.macro .cfi.all_vectorfp op
  .irp reg,q0,q1,q2,q3,q4,q5,q6,q7,q8,q9,q10,q11,q12,q13,q14,q15,q16,q17,q18,q19,q20,q21,q22,q23,q24,q25,q26,q27,q28,q29,q30,q31
    \op \reg
  .endr
.endm

.macro stp.spill reg1, reg2
  stp \reg1, \reg2, [sp, #-16]!
  .cfi_adjust_cfa_offset 16
  .cfi_rel_offset \reg1, 0
  .ifnc xzr,\reg2
    .cfi_rel_offset \reg2, 8
  .endif
.endm

.macro ldp.reload reg1, reg2
  ldp \reg1, \reg2, [sp], #16
  .cfi_adjust_cfa_offset -16
  .cfi_same_value \reg1
  .ifnc xzr,\reg2
    .cfi_same_value \reg2
  .endif
.endm

.macro callgraph.call target
  bl \target
.endm

.macro callgraph.tail target
  b \target
.endm

#elif defined(__arm__)

#ifdef __thumb__
.thumb
pcrel.bias = 4
#else
pcrel.bias = 8
#endif

.macro read_tp reg, cond=
  mrc\cond p15, #0, \reg, c13, c0, #3
.endm

.macro .cfi.all_integer op
  .irp reg,r0,r1,r2,r3,r4,r5,r6,r7,r8,r9,r10,r11,r12,r14
    \op \reg
  .endr
.endm

.macro .cfi.all_vectorfp op
  .irp reg,q0,q1,q2,q3,q4,q5,q6,q7,q8,q9,q10,q11,q12,q13,q14,q15,q16,q17,q18,q19,q20,q21,q22,q23,q24,q25,q26,q27,q28,q29,q30,q31
    \op \reg
  .endr
.endm

.macro _.pushpop.adjust on_reg, adjust, regs:vararg
  \adjust = 0
  .irp reg,\regs
    .ifnb \reg
      \adjust = \adjust + 4
      \on_reg \reg, \adjust
    .endif
  .endr
.endm

.macro _.push.spill.cfi reg, adjust
  \adjust\().\reg = \adjust
.endm

.macro _.push.spill adjust, regs:vararg
  push {\regs}
  .save {\regs}
  _.pushpop.adjust _.push.spill.cfi, \adjust, \regs
  .cfi_adjust_cfa_offset \adjust
  .irp reg, \regs
    .cfi_rel_offset \reg, \adjust\().\reg
  .endr
.endm

.macro push.spill regs:vararg
  _.push.spill .L.push.spill.\@.adjust, \regs
.endm

.macro _.pop.reload.cfi reg, adjust
  .cfi_same_value \reg
.endm

.macro pop.reload regs:vararg
  pop {\regs}
  _.pushpop.adjust _.pop.reload.cfi, .L.pop.reload.\@.adjust, \regs
  .cfi_adjust_cfa_offset -.L.pop.reload.\@.adjust
.endm

.macro callgraph.call target
  bl \target
.endm

.macro callgraph.tail target
  b \target
.endm

#elif defined(__riscv)

.macro .cfi.all_vector op
#ifdef __riscv_v
  .irp reg,v0,v1,v2,v3,v4,v5,v6,v7,v8,v9,v10,v11,v12,v13,v14,v15,v16,v17,v18,v19,v20,v21,v22,v23,v24,v25,v26,v27,v28,v29,v30,v31
    \op \reg
  .endr
#endif
.endm

.macro .cfi.all_integer op
  .irp reg,x1,x2,x3,x4,x5,x6,x7,x8,x9,x10,x11,x12,x13,x14,x15,x16,x17,x18,x19,x20,x21,x22,x23,x24,x25,x26,x27,x28,x29,x30,x31
    \op \reg
  .endr
.endm

.macro .cfi.all_vectorfp op
#ifdef __riscv_f
  .irp reg,f0,f1,f2,f3,f4,f5,f6,f7,f8,f9,f10,f11,f13,f14,f15,f16,f17,f18,f19,f20,f21,f22,f23,f24,f25,f26,f27,f28,f29,f30,f31,f12
    \op \reg
  .endr
#endif
  .cfi.all_vector \op
.endm

.macro callgraph.call target
  call \target
.endm

.macro callgraph.tail target
  tail \target
.endm

#elif defined(__x86_64__) || defined(__i386__)

#if defined(__i386__)
#define LIBC_ASM_REGSIZE 4
#else
#define LIBC_ASM_REGSIZE 8
#endif

.macro .cfi.all_integer op
  .irp reg,%rax,%rbx,%rcx,%rdx,%rsi,%rdi,%rbp,%rsp,%r8,%r9,%r10,%r11,%r12,%r13,%r14,%r15
    \op \reg
  .endr
.endm

.macro .cfi.all_vectorfp op
  .irp reg,%xmm0,%xmm1,%xmm2,%xmm3,%xmm4,%xmm5,%xmm6,%xmm7,%xmm8,%xmm9,%xmm10,%xmm11,%xmm12,%xmm13,%xmm14,%xmm15,%mm0,%mm1,%mm2,%mm3,%mm4,%mm5,%mm6,%mm7,%st(0),%st(1),%st(2),%st(3),%st(4),%st(5),%st(6),%st(7)
    \op \reg
  .endr
.endm

.macro push.spill reg
  push \reg
  .cfi_adjust_cfa_offset LIBC_ASM_REGSIZE
  .cfi_rel_offset \reg, 0
.endm

.macro pop.reload reg
  pop \reg
  .cfi_adjust_cfa_offset -LIBC_ASM_REGSIZE
  .cfi_same_value \reg
.endm

.macro callgraph.call target
  call \target
.endm

.macro callgraph.tail target
  jmp \target
.endm

#endif

#endif // __ASSEMBLER__ // clang-format on

#endif // LLVM_LIBC_SRC___SUPPORT_MACROS_ASM_H
