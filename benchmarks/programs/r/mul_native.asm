; 5 * 3 with the MUL instruction (16-bit configs only). Expected: R0 = 15
LDI R0, 5
LDI R1, 3
MUL R0, R1
HLT
