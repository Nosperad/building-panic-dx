/* =====================================================================
 *  jeu.h : outils communs à tous les fichiers qui manipulent les objets du jeu
 * =====================================================================
 *  Le jeu d'origine est écrit en C++ : chaque objet commence par un pointeur vers sa
 *  « table de méthodes » (vtable), suivi de ses champs. Tant que toutes les structures
 *  n'ont pas reçu de nom, on accède aux champs par leur position (décalage en octets).
 */
#ifndef JEU_H
#define JEU_H
#include "bp.h"

/* F(type, objet, décalage) : le champ de type « type » situé à « décalage » octets
   du début de l'objet. Exemple : F(int, joueur, 0x14) = position x du joueur. */
#define F(type, o, off) (*(type *)((uint8_t *)(o) + (off)))

/* convention d'appel des méthodes C++ de Visual C++ : l'objet est passé dans ECX */
#define THISCALL __attribute__((thiscall))

/* VT(objet) : la table de méthodes de l'objet ; VT(o)[n] = méthode n° n */
#define VT(o) (*(void ***)(o))

/* types des méthodes selon leurs paramètres (en plus de l'objet) :
   M0 = aucun paramètre, M1 = un, M2 = deux, M3 = trois ; suffixe « i » = renvoie un entier */
typedef void (THISCALL *M0)(void *);
typedef void (THISCALL *M1)(void *, uint32_t);
typedef void (THISCALL *M2)(void *, uint32_t, uint32_t);
typedef void (THISCALL *M3)(void *, uint32_t, uint32_t, uint32_t);
typedef int  (THISCALL *M0i)(void *);
typedef int  (THISCALL *M1i)(void *, uint32_t);
typedef int  (THISCALL *M2i)(void *, uint32_t, uint32_t);
typedef int  (THISCALL *M3i)(void *, uint32_t, uint32_t, uint32_t);

/* bibliothèque C du jeu (réécrite dans game_engine.c) */
__attribute__((unused)) static void *(*const nouveau)(size_t) = (void *(*)(size_t))0x00426050;   /* allocation (operator new) */
__attribute__((unused)) static void (*const liberer)(void *) = (void (*)(void *))0x00425800;     /* libération (free) */
__attribute__((unused)) static int (*const hasard)(void) = (int (*)(void))0x004260D0;           /* rand() du jeu (même suite de tirages) */

/* ---------------------------------------------------------------------
 *  Objet joueur (classe 0x42FB08) : champs nommés (voir aussi l'en-tête de joueurs.c)
 * --------------------------------------------------------------------- */
#define J_HAUTEUR(j)     F(int, j, 0x1C)        /* position verticale (étage x 100 + 20 une fois posé) */
#define J_PERSO(j)       F(uint8_t, j, 0x68)    /* personnage (0 ouvrier, 1 grand-mère...) : sert aussi de couleur */
#define J_BONUS(j)       F(uint8_t, j, 0x69)    /* bonus en cours (0 aucun, 1 bottes, 2 rouleau, 4 invincibilité...) */
#define J_ETAT(j)        F(uint8_t, j, 0x6A)    /* 0 repos, 1 petit saut, 2 monte, 3 descend, 5 coloriage, 6 plafond, 9/10 touché... */
#define J_DIRECTION(j)   F(uint8_t, j, 0x6B)    /* direction demandée cette image (-1, +1, 0 = aucune) */
#define J_PHASE(j)       F(uint8_t, j, 0x6C)    /* phase du saut : 1 élan, 2 en l'air, 0 réception */
#define J_VITESSE_NIV(j) F(uint8_t, j, 0x6D)    /* niveau de vitesse (bonus bottes) */
#define J_ETAGE(j)       F(uint16_t, j, 0x6E)   /* étage : 0 = tout en haut ... 3 = tout en bas */
#define J_BONUS_RESTE(j) F(int, j, 0x70)        /* images restantes du bonus */
#define J_NUMERO(j)      F(int, j, 0x7C)        /* joueur 1 (0) ou joueur 2 (1) */
#define J_VX(j)          F(double, j, 0x80)     /* vitesse horizontale */
#define J_IMPULSION(j)   F(double, j, 0x88)     /* vitesse verticale au moment de sauter */
#define J_SOL_VISE(j)    F(int, j, 0x90)        /* hauteur du sol où le saut doit se poser */
#define J_SONS(j)        F(void *, j, 0xB8)     /* banque de bruitages */

/* ---------------------------------------------------------------------
 *  Carreau de l'immeuble (« panneau », classe 0x42FEC8) : champs nommés
 * --------------------------------------------------------------------- */
#define P_COULEUR(p)    F(uint8_t, p, 0x64)    /* 0 joueur 1, 1 joueur 2, 2 ennemis (couleur = personnage) */
#define P_ETAPE(p)      F(uint8_t, p, 0x65)    /* tiers colorié : 0, 1, 2 (2 = carreau terminé) */
#define P_CHANGE(p)     F(uint8_t, p, 0x66)    /* animation de changement en cours */
#define P_PRIME(p)      F(int, p, 0x68)        /* 1 = prime de 100 points (carreau fait seul de bout en bout) */
#define P_POINTS(p)     F(int, p, 0x6C)        /* points du carreau (outil qui le finit d'un coup) */
#define P_CORPS(p)      F(void *, p, 0x70)
#define P_ETINCELLE(p)  F(void *, p, 0x74)     /* étincelle de travail */

/* ---------------------------------------------------------------------
 *  Ouvrier ennemi (ouvriers.c, ouvriers_actions.c) : champs nommés
 * --------------------------------------------------------------------- */
#define O_EN_MOUVEMENT(e)   F(int, e, 0x3C)
#define O_CONTACTS(e)       F(uint16_t, e, 0x5C)   /* rempli par les collisions */
#define O_DERNIER_TOUCHE(e) F(void *, e, 0x60)     /* dernier objet touché */
#define O_REFLEXION(e)      F(int, e, 0x68)        /* compteur avant la prochaine décision */
#define O_ETAT(e)           F(uint8_t, e, 0x6C)    /* 0 repos/réflexion, 1 marche, 2 action propre au type... */
#define O_PHASE(e)          F(uint8_t, e, 0x6D)
#define O_TYPE(e)           F(uint8_t, e, 0x6E)    /* type d'ouvrier (indice des tables) */
#define O_VIE(e)            F(uint16_t, e, 0x70)
#define O_ETAGE(e)          F(uint16_t, e, 0x72)   /* 0 = tout en haut */
#define O_MINUTEUR(e)       F(int, e, 0x74)
#define O_EN_L_AIR(e)       F(int, e, 0x78)
#define O_SOL_VISE(e)       F(int, e, 0x7C)        /* hauteur du sol où il doit se poser */
#define O_PORTEE(e)         F(int, e, 0x80)
#define O_LIMITE_G(e)       F(int, e, 0x84)        /* limites de sa ronde */
#define O_LIMITE_D(e)       F(int, e, 0x88)
#define O_NB_OBJETS(e)      F(int, e, 0x8C)        /* objets à lâcher */
#define O_COLLISIONS(e)     F(void *, e, 0x9C)
#define O_EFFET(e)          F(void *, e, 0xA0)
#define O_SONS(e)           F(void *, e, 0xA8)

/* ---------------------------------------------------------------------
 *  Fonctions du jeu appelées par leur adresse d'origine (toutes réécrites en C :
 *  l'adresse renvoie vers la fonction indiquée). jeu_xxx(o, ...) = appel de la méthode.
 * --------------------------------------------------------------------- */
#define jeu_anim_lancer          ((M1)0x00401650)   /* lance l'animation n (sprites.c anim_set) */
#define jeu_anim_avancer         ((M0)0x004016F0)   /* avance l'animation d'une image (sprites.c anim_step) */
#define jeu_anim_avancer_fin     ((M0i)0x004016F0)   /* idem, renvoie 1 si l'animation vient de finir ou reboucler */
#define jeu_anim_arreter         ((M0)0x004016D0)   /* aucune animation (sprites.c anim_reset) */
#define jeu_sprite_detruire      ((M0)0x004012D0)   /* destructeur de l'objet affichable de base (noyau.c) */
#define jeu_objet_activer        ((M0)0x004010E0)   /* noyau.c objet_activer */
#define jeu_objet_afficher       ((M2)0x00401060)   /* place l'objet en (x, y) (noyau.c objet_afficher) */
#define jeu_double_prendre       ((M0)0x00401810)   /* noyau.c double_prendre */
#define jeu_double_detruire      ((M0)0x00401800)   /* noyau.c double_detruire */
#define jeu_scene_detruire       ((M0)0x00401F00)   /* destructeur de scène (noyau.c) */
#define jeu_fondu_sortie         ((M2)0x00402220)   /* fondu de sortie (noyau.c) */
#define jeu_pal_anim_ajouter     ((M1)0x00402B70)   /* ajoute une animation de palette (scene.c) */
#define jeu_pal_anim_retirer     ((M2)0x00402BF0)   /* retire une animation de palette (scene.c) */
#define jeu_score_rafraichir     ((M0)0x00404800)   /* compteurs.c score_rafraichir */
#define jeu_menus_construire     ((M0)0x004130F0)   /* lecture des touches des menus (entrees.c) */
#define jeu_joueur_direction     ((M1)0x004151B0)   /* joueurs.c joueur_direction */
#define jeu_joueur_capture       ((M2i)0x00415380)   /* joueurs.c joueur_capture : 1 si le joueur est touché */
#define jeu_joueur_rebond        ((M0)0x004156D0)   /* joueurs.c joueur_rebond */
#define jeu_joueur_degats        ((M1i)0x00415760)   /* joueurs.c joueur_degats */
#define jeu_maj_record           ((M0)0x0041ED50)   /* partie.c maj_record */
#define jeu_vitesse_construire   ((M1)0x00424370)   /* physique d'un objet (physique.c vitesse_construire) */
#define jeu_zone_construire      ((M2)0x00423DC0)   /* zone de contact (physique.c zone_construire) */
#define jeu_zone_contact         ((M1i)0x00423F30)   /* physique.c zone_contact : 1 si contact */
#define jeu_projectile_toucher   ((M0)0x004236D0)   /* panneaux.c projectile_toucher */
#define jeu_erreur               ((int (*)(int, int, const void *))0x00406A60)   /* message d'erreur du jeu (multimedia.c erreur3) */
#define jeu_sprite_construire    ((void *(THISCALL *)(void *, void *, void *, const void *))0x00401210)   /* constructeur de l'objet affichable de base (noyau.c) : (objet, scène, images, animations) */
#define jeu_anime_construire     ((void (THISCALL *)(void *, void *, void *, uint32_t, int))0x00403E20)   /* sprite animé (decors.c anime_construire) */
#define jeu_scene_construire     ((void (THISCALL *)(void *, uint32_t))0x00401D60)   /* constructeur de scène (noyau.c) */
#define jeu_decor_construire     ((void (THISCALL *)(void *, void *, void *, uint32_t))0x00403220)   /* decors.c decor_construire */
#define jeu_vitesse_dx           ((void (THISCALL *)(void *, double))0x004243D0)   /* déplacement horizontal (physique.c vitesse_dx) */
#define jeu_musique_fermer       ((void (*)(void))0x00406EA0)   /* arrête la musique (game_engine.c music_close) */

#endif
