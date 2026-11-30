; 5 * 3 by repeated addition. Expected: R0 = 15
LDI R0, 0
LDI R1, 5
LDI R2, 3
loop:
ADD R0, R1
SUBI R2, 1
JNZ loop
HLT
