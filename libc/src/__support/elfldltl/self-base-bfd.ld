/*===----------------------------------------------------------------------===*
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===----------------------------------------------------------------------===*/

/*
 * This is included as an input linker script when the library is used.  See
 * self-base.ld, which is used with others linkers.  This version is used
 * instead with GNU (BFD) ld because on some targets such as aarch64-elf, the
 * definition using __ehdr_start doesn't work when it should.  This version
 * instead uses a linker script expression that works for BFD in uses that
 * have come up, but not necessarily for other linkers.
 */
PROVIDE_HIDDEN(elfldltl.kBase = SEGMENT_START("text-segment", 0));
