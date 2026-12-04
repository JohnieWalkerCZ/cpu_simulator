; Demo for configs/16bit_lab.json: 8x8 grid_display "Screen" at 0xF100-0xF13F.
; One address per pixel (a STORE of any non-zero value lights it), address = 0xF100 + y*8 + x. Non-zero = lit.
; Draws a diagonal (0,0)..(7,7), then a frame around the border.
;
; R0 = pixel address, R1 = value to write (1), R2 = loop counter, R4 = watchdog KICK
;
; 16bit_lab has a WatchdogTimer (0xF020) that raises an interrupt after 200 ticks,
; so every loop iteration kicks it with a dummy write.

    LDI R1, 1
    LDI R0, 0xF100
    LDI R2, 8
    LDI R4, 0xF020

diag:                       ; step 9 = next row + next column
    STORE R1, R0
    STORE R1, R4            ; kick watchdog
    ADDI R0, 9
    SUBI R2, 1
    JNZ diag

    LDI R0, 0xF100          ; top row
    LDI R2, 8
top:
    STORE R1, R0
    STORE R1, R4            ; kick watchdog
    ADDI R0, 1
    SUBI R2, 1
    JNZ top

    LDI R0, 0xF138          ; bottom row
    LDI R2, 8
bottom:
    STORE R1, R0
    STORE R1, R4            ; kick watchdog
    ADDI R0, 1
    SUBI R2, 1
    JNZ bottom

    LDI R0, 0xF108          ; left column, rows 1..6
    LDI R2, 6
left:
    STORE R1, R0
    STORE R1, R4            ; kick watchdog
    ADDI R0, 8
    SUBI R2, 1
    JNZ left

    LDI R0, 0xF10F          ; right column, rows 1..6
    LDI R2, 6
right:
    STORE R1, R0
    STORE R1, R4            ; kick watchdog
    ADDI R0, 8
    SUBI R2, 1
    JNZ right

    HLT
