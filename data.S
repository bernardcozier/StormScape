.section .rdata,"dr"
.balign 16
.globl filters
filters:
.incbin "Pairs.bin"
.globl stereo_bank
stereo_bank:
.incbin "stereo.bin"

.globl ear_samples
ear_samples:
.incbin "ears.bin"

.globl bg_samples
bg_samples:
.incbin "background.bin"

.globl hitBank
hitBank:
.incbin "hits.bin"

.globl extraBank
extraBank:
.incbin "extra.bin"

.globl ambient
ambient:
.incbin "ambient.bin"

.globl leftRain
leftRain:
.incbin "left.bin"
