/* Minimal stub for Linux syntax-checking only; see neutrino.h stub. */
#ifndef PG_STUB_DISPATCH_H
#define PG_STUB_DISPATCH_H
typedef struct dispatch dispatch_t;
typedef struct{ dispatch_t *dpp; int chid; int mgrid; int coid; } name_attach_t;
name_attach_t *name_attach(dispatch_t *dpp,const char *path,unsigned flags);
int name_detach(name_attach_t *attach,unsigned flags);
int name_open(const char *path,unsigned flags);
int name_close(int fd);
#endif
