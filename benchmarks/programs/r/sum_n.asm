; 1 + 2 + ... + 20. Expected: R0 = 210
LDI R0, 0
LDI R2, 20
loop:
ADD R0, R2
SUBI R2, 1
JNZ loop
HLT
