#ifndef OPENUG2_FE_SPONSOR_H
#define OPENUG2_FE_SPONSOR_H
#include "career.h"
#include "gui_view.h"
#include "ugui/ugui_controller.h"
#include "ugui/ugui_face.h"
typedef struct FeSponsor {
    CdSponsor offer[CD_MAX_STAGES]; int index[CD_MAX_STAGES], eligible[CD_MAX_STAGES], n, sel, page;
    int rewards;
    int detail_first, detail_count;
    long long bank;
    uint32_t url_purse;
    char signing[32], url[32], purse[32], balance[48], name[96], body[1024], races[256];
    char detail_rows[9][1024];
} FeSponsor;
enum { FSP_NONE, FSP_PAGE, FSP_SIGN, FSP_LEAVE };
void fsp_detail_text(char *dst, size_t cap, const char *src);
typedef float (*FspMeasure)(const char *text, void *ctx);
float fsp_measure_inline(const char *text, FspMeasure text_width, FspMeasure token_width, void *ctx);
float fsp_token_width(const char *name, const UgAssets *assets, const UgController *controller, float scale);
float fsp_text_width(const char *text, const UgFace *face, float scale);
float fsp_rendered_width(const char *text, const UgFace *face, const UgAssets *assets,
                         const UgController *controller, float scale);
void fsp_wrap_text(char *dst, size_t cap, const char *src, float width, FspMeasure measure, void *ctx);
int fsp_detail_row_count(const char *source, const char *wrapped);
void fsp_visible_rows(char *dst, size_t cap, const char *wrapped, int first, int count);
void fsp_project_rows(char rows[9][1024], const char *wrapped);
void fsp_project_rows_at(char rows[9][1024], const char *wrapped, int first);
void fsp_scrollbar(UgScene *scene, int count, int first);
void fsp_open(FeSponsor *, const CareerData *, const CareerState *);
void fsp_open_rewards(FeSponsor *, const CareerData *, const CareerState *);
int fsp_input(FeSponsor *, int input);
const char *fsp_package(const FeSponsor *);
int fsp_bind(FeSponsor *, GvScreen *, const UgAssets *);
int fsp_sync(FeSponsor *, GvScreen *);
void fsp_draw(FeSponsor *, GvScreen *, UgCanvas *);
#endif
