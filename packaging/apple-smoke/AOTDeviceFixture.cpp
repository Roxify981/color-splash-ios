// Original toy functions, NOT recompiled title code or a fake game engine.
#include "ppc.h"
extern "C" {
void imp_fake_Add(Cpu*);
void f_00009000(Cpu* cpu) { cpu->r[0] += g_ppc_mem_base[0]; }
void f_E00002000(Cpu* cpu) { f_00009000(cpu); imp_fake_Add(cpu); }
}
