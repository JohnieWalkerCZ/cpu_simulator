; Demo for configs/16bit_lab.json: 16x16 color_display "LCD" at 0xF200-0xF2FF,
; format RGB565, "pixels" mode: one data word per pixel, address = 0xF200 + y*16 + x.
; Paints a gradient: red grows with x, green with y, blue shrinks with x.
;
; RGB565 = rrrrr gggggg bbbbb, so  color = (x << 12) | (y << 6) | (15 - x).
;
; R0 = pixel address, R1 = color, R2 = x, R3 = y, R4 = watchdog KICK, R5 = scratch
; 16bit_lab has a WatchdogTimer (0xF020) that raises an interrupt after 200 ticks,
; so every pixel kicks it with a dummy write.

    LDI R4, 0xF020
    LDI R0, 0xF200
    LDI R3, 0

row:
    LDI R2, 0

col:
    MOV R1, R2
    SHL R1, 12              ; red = x
    MOV R5, R3
    SHL R5, 6               ; green = y
    OR R1, R5
    LDI R5, 15
    SUB R5, R2              ; blue = 15 - x
    OR R1, R5
    STORE R1, R0            ; plot
    STORE R1, R4            ; kick watchdog
    ADDI R0, 1
    ADDI R2, 1
    MOV R5, R2
    SUBI R5, 16
    JNZ col

    ADDI R3, 1
    MOV R5, R3
    SUBI R5, 16
    JNZ row

    HLT
