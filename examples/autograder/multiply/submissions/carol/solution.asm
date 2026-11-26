; Computes R0 but forgets to store it.
LDI R0, 0
ADD R2, R0
JZ done
loop:
ADD R0, R1
SUBI R2, 1
JNZ loop
done:
HLT
