#ifndef OPENUG2_FE_GARAGE_H
#define OPENUG2_FE_GARAGE_H
#include "career.h"
#include "gui_view.h"
typedef struct FeGarage FeGarage;
enum { FEG_HUB,FEG_SLOTS,FEG_PARTS,FEG_BRANDS,FEG_RIMS,FEG_EMPTY,FEG_VIS_MENU,FEG_VIS_PARTS };
typedef int (*FegSaveFn)(void *,const char *car,const GarageRequest *);
/* type -1 restores Quick Race; other values use career shop categories. */
int feg_shop(FeGarage *,int type,uint32_t slots);
typedef int (*FegVisualBuyFn)(void *,int group,unsigned slot,uint32_t key);
void feg_visual_shop(FeGarage *,const CareerState *,const CareerData *,int group,FegVisualBuyFn,void *);
int feg_visual_target(FeGarage *,int slot);
int feg_set_save(FeGarage *,FegSaveFn,void *);
int feg_busy(const FeGarage *);
FeGarage *feg_create(const char *root);
void feg_destroy(FeGarage *);
/* Optional prevalidated host cache; also permits asset-free navigation tests. */
int feg_use_catalog(FeGarage *,const GarageCatalog *,const GarageConfig *);
int feg_use_rims(FeGarage *,const GarageRims *);
int feg_current(FeGarage *,const char *car,const GarageConfig *);
int feg_open(FeGarage *,GvScreen *,UgAssets *);
/* 0 unchanged, 1 rebuild package, 2 return to Main. Inputs use FES_IN_* values. */
int feg_input(FeGarage *,int input);
/* Text key of the open question, or with *notice set of a warning or refusal; 0 = none. */
uint32_t feg_question(const FeGarage *,int *notice);
void feg_seen(FeGarage *);            /* the notice was read; a purchase question may follow */
void feg_asked(FeGarage *,int on);    /* the host shows it in a dialog: the header keeps its title */
int feg_advance(FeGarage *,float seconds);
int feg_sync(FeGarage *,GvScreen *,float ms);
int feg_visual_preview(const FeGarage *,unsigned *slot,uint32_t *key);
int feg_take(FeGarage *,GarageRequest *);
/* Returns true when the matching request was applied, including any Keep save. */
int feg_ack(FeGarage *,uint32_t serial,int success,const char *error);
const char *feg_status(const FeGarage *);
int feg_panel_slot(const FeGarage *);
/* The career's one-page browser: Left and Right change the kind of part, Up and Down the part. */
int feg_browser(const FeGarage *);
/* Route touches to the vertical list only while it is active. */
int feg_side_list(const FeGarage *);
int feg_locked(const FeGarage *);   /* the last Accept met a locked part */
/* Visual rating in stars, as fitted and with the part on show. 0 on pages without the rating bar. */
int feg_rating(const FeGarage *,float *fitted,float *shown);
int feg_open_slot(const FeGarage *);     /* the same for the panels it opens: carbon hoods stay shut, split hoods open */
int feg_page(const FeGarage *);
#endif
