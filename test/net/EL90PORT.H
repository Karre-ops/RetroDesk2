/* EL90PORT.H - statt der Ports das Registermodell: eingebunden von src/drv/EL90X.C und src/k32/drv/EL90X.C mit -dEL_PROBE (test/el90x.sh)
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <string.h>
#include <setjmp.h>
#ifdef __386__
#define FERNM
#else
#define FERNM __far
#endif
#include "EL90MOD.H"
#define pwl(o, r) pl((WORD)(o), (WORD)(r))
#define pws(o, r, w) ps((WORD)(o), (WORD)(r), (WORD)(w))
#define e8(r) m8((WORD)(io + (r) - BASIS))
#define e16(r) m16((WORD)(io + (r) - BASIS))
#define e32(r) m32((WORD)(io + (r) - BASIS))
#define a8(r, v) m8s((WORD)(io + (r) - BASIS), (BYTE)(v))
#define a16(r, v) m16s((WORD)(io + (r) - BASIS), (WORD)(v))
#define a32(r, v) m32s((WORD)(io + (r) - BASIS), (v))
