; Iterative Fibonacci: after n steps R0 = F(n). n = 10, expected: R0 = 55
LDI R0, 0
LDI R1, 1
LDI R2, 10
loop:
MOV R3, R0
ADD R3, R1
MOV R0, R1
MOV R1, R3
SUBI R2, 1
JNZ loop
HLT
