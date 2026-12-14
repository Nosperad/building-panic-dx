/* =====================================================================
 *  objet_base.h : champs et méthodes communs des objets du jeu et de la scène de partie
 *  (inclus par les fichiers qui n'utilisent pas ces noms pour autre chose)
 * =====================================================================*/
#ifndef OBJET_BASE_H
#define OBJET_BASE_H
#include "jeu.h"

/* ---------------------------------------------------------------------
 *  Objet affichable de base (sprite, classe 0x42F0C8 et dérivées) : champs communs
 * --------------------------------------------------------------------- */
#define X(o)      F(int, o, 0x14)      /* position à l'écran */
#define Y(o)      F(int, o, 0x18)
#define ACTIF(o)  F(int, o, 0x2C)      /* 1 = présent dans le niveau (mis à jour et affiché) */

/* méthodes communes */
__attribute__((unused)) static void detruire(void *o) { ((M1)VT(o)[0])(o, 1); }                 /* détruit et libère */
__attribute__((unused)) static void desactiver(void *o) { ((M0)VT(o)[6])(o); }                   /* retire du niveau */
__attribute__((unused)) static void anim(void *o, uint16_t a) { ((M1)0x00401650)(o, a); }        /* lance l'animation a */

/* ---------------------------------------------------------------------
 *  Scène de partie (niveau en cours) et partie (réglages, joueurs)
 * --------------------------------------------------------------------- */
#define ENTREES(s)    F(uint8_t *, s, 0x8D4)          /* lecture des touches */
#define PARTIE(s)     F(uint8_t *, s, 0x914)          /* objet partie */
#define JOUEUR(s, j)  F(uint8_t *, s, 0x918 + (j) * 4)
#define IMAGES(s)     F(uint8_t *, s, 0xA94)          /* banque d'images de la scène */
#define IMG(s, off)   F(void *, IMAGES(s), off)
#define OPTIONS(p)    F(uint16_t, p, 8)               /* options de la partie (mode 1 ou 2 joueurs...) */
#define NB_JOUEURS(p) ((OPTIONS(p) & 0x202) != 0 ? 2 : 1)


#endif
