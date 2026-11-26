; Right results, but 7 x 0 wraps R2 to 255 and loops 256 times.
LDI R0, 0
loop:
ADD R0, R1
SUBI R2, 1
JNZ loop
STOREI R0, 0x2000
HLT
