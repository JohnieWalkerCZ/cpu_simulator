; 5 * 3 by repeated addition. Expected: A = 15
LDI A, 0
LDI B, 5
LDI C, 3
loop:
ADD A, B
SUBI C, 1
JNZ loop
HLT
