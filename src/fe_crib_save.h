#ifndef FE_CRIB_SAVE_H
#define FE_CRIB_SAVE_H
/* Ordinary PC crib save: check an existing profile, write, then deliver the result. */
typedef enum { FCS_CLOSED, FCS_CONFIRM, FCS_CHECK, FCS_OVERWRITE, FCS_OVERWRITE_YES,
               FCS_OVERWRITE_NO, FCS_RECONFIRM, FCS_REQUEST,
               FCS_PENDING, FCS_DELIVER, FCS_RESULT, FCS_FINISH } FcsPage;
typedef struct { FcsPage page; int autosave, exists, yes, success, ticks; } FeCribSave;
static inline void fcs_open(FeCribSave *s, int autosave, int exists) {
    *s = (FeCribSave){.page = autosave ? FCS_CHECK : FCS_CONFIRM,
                      .autosave = !!autosave, .exists = !!exists};
}
/* One call represents a PC manager update. The caller supplies the actual write result. */
static inline int fcs_take_write(FeCribSave *s) {
    if (s->page == FCS_CHECK) {
        s->page = s->exists && !s->autosave ? FCS_OVERWRITE : FCS_REQUEST;
        s->yes = 0;
    } else if ((s->page == FCS_OVERWRITE_YES || s->page == FCS_OVERWRITE_NO) && --s->ticks <= 0) {
        if (s->page == FCS_OVERWRITE_YES) s->page=FCS_REQUEST;
        else { s->page=FCS_RECONFIRM; s->ticks=1; }
    } else if (s->page == FCS_REQUEST) {
        s->page = FCS_PENDING; return 1;
    } else if (s->page == FCS_DELIVER) {
        if (s->success && s->autosave) { s->page=FCS_FINISH; s->ticks=2; }
        else s->page=FCS_RESULT;
    } else if (s->page == FCS_RECONFIRM && --s->ticks <= 0) {
        s->page=FCS_CONFIRM; s->yes=0;
    } else if (s->page == FCS_FINISH && --s->ticks <= 0) s->page=FCS_CLOSED;
    return 0;
}
static inline void fcs_write_result(FeCribSave *s, int success) {
    if (s->page != FCS_PENDING) return;
    s->success = !!success; s->page = FCS_DELIVER;
}
static inline void fcs_direction(FeCribSave *s, int right) {
    if (s->page == FCS_CONFIRM || s->page == FCS_OVERWRITE) s->yes = !right;
}
static inline void fcs_accept(FeCribSave *s) {
    if (s->page == FCS_CONFIRM) s->page = s->yes ? FCS_CHECK : FCS_CLOSED;
    else if (s->page == FCS_OVERWRITE) {
        s->page=s->yes ? FCS_OVERWRITE_YES : FCS_OVERWRITE_NO; s->ticks=2;
    } else if (s->page == FCS_RESULT) { s->page=FCS_FINISH; s->ticks=3; }
}
#endif
