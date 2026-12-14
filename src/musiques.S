/* Les 7 musiques du jeu (BPBGM01..07.MID), embarquées dans l'exe autonome (voir midi.c) */
        .section .rdata,"dr"
_bpbgm01: .incbin "../original/BPBGM01.MID"
_bpbgm01_fin:
_bpbgm02: .incbin "../original/BPBGM02.MID"
_bpbgm02_fin:
_bpbgm03: .incbin "../original/BPBGM03.MID"
_bpbgm03_fin:
_bpbgm04: .incbin "../original/BPBGM04.MID"
_bpbgm04_fin:
_bpbgm05: .incbin "../original/BPBGM05.MID"
_bpbgm05_fin:
_bpbgm06: .incbin "../original/BPBGM06.MID"
_bpbgm06_fin:
_bpbgm07: .incbin "../original/BPBGM07.MID"
_bpbgm07_fin:
        .p2align 2
        .globl _bp_musiques
_bp_musiques:
        .long _bpbgm01
        .long _bpbgm02
        .long _bpbgm03
        .long _bpbgm04
        .long _bpbgm05
        .long _bpbgm06
        .long _bpbgm07
        .globl _bp_musiques_fin
_bp_musiques_fin:
        .long _bpbgm01_fin
        .long _bpbgm02_fin
        .long _bpbgm03_fin
        .long _bpbgm04_fin
        .long _bpbgm05_fin
        .long _bpbgm06_fin
        .long _bpbgm07_fin

/* NOUVEAU (Building Panic DX) : logo du menu principal, 560 × 160 points, une couleur par octet
   (numéros de la palette d'origine de BMP_TITLE), lignes de bas en haut ; voir resources.c */
        .section .rdata,"dr"
        .globl _bp_logo_dx
_bp_logo_dx: .incbin "logo_dx.bin"
        .globl _bp_logo_dx_rgba
_bp_logo_dx_rgba: .incbin "logo_dx.rgba"
