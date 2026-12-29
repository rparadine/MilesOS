; File: font.asm
; Description: Places the console's font file inside the kernel.
; Future features:
;   - Fonts with more characters, for other languages

section .rodata

; extern const uint8_t font_file[];
global font_file:data
font_file:
    incbin "third_party/terminus/Lat15-Terminus16.psf"
