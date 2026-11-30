; 1 + 2 + ... + 20. Expected: A = 210
LDI A, 0
LDI C, 20
loop:
ADD A, C
SUBI C, 1
JNZ loop
HLT
