; Demo for configs/16bit_lab.json: 16x16 color_display "Canvas" at 0xF300-0xF304,
; format RGB888, "registers" mode. A 24-bit colour does not fit one 16-bit data
; word, so the display is drawn through registers:
;   0xF300 X   0xF301 Y   0xF302 COLOR (bits 15..0)   0xF303 COLOR_HI (bits 31..16)
;   0xF304 CMD (1 = plot pixel (X,Y) with the colour, 2 = fill, 3 = clear)
; Paints a gradient: red = x*16, green = y*16, blue = 0x80.
;   RGB888 = 0xRRGGBB  ->  COLOR_HI = 0x00RR, COLOR = 0xGGBB
;
; R0 = scratch, R1 = scratch, R2 = x, R3 = y, R4 = watchdog KICK, R5 = register address
; 16bit_lab has a WatchdogTimer (0xF020) that raises an interrupt after 200 ticks,
; so every pixel kicks it with a dummy write.

    LDI R4, 0xF020
    LDI R3, 0

row:
    LDI R2, 0

col:
    LDI R5, 0xF300
    STORE R2, R5            ; X
    ADDI R5, 1
    STORE R3, R5            ; Y
    ADDI R5, 1              ; -> COLOR
    MOV R0, R3
    SHL R0, 12              ; green = y*16, in the high byte of COLOR
    LDI R1, 0x80
    OR R0, R1               ; blue = 0x80, low byte
    STORE R0, R5
    ADDI R5, 1              ; -> COLOR_HI
    MOV R0, R2
    SHL R0, 4               ; red = x*16
    STORE R0, R5
    ADDI R5, 1              ; -> CMD
    LDI R0, 1
    STORE R0, R5            ; plot
    STORE R0, R4            ; kick watchdog
    ADDI R2, 1
    MOV R1, R2
    SUBI R1, 16
    JNZ col

    ADDI R3, 1
    MOV R1, R3
    SUBI R1, 16
    JNZ row

    HLT
