; Correct: checks for a zero multiplier first.
LDI R0, 0
ADD R2, R0      ; R0 is 0, so this only sets Z when R2 == 0
JZ done
loop:
ADD R0, R1
SUBI R2, 1
JNZ loop
done:
STOREI R0, 0x2000
HLT
