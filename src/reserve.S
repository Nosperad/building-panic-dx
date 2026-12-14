/* Zone réservée pour l'image du jeu d'origine (voir autonome.c) : section non initialisée,
   aucune place dans le fichier. */
        .section .bpjeu,"bw"
        .globl _RESERVE
        .p2align 12
_RESERVE:
        .space 0x900000
