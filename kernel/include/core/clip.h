#ifndef RIGA_CORE_CLIP_H
#define RIGA_CORE_CLIP_H

#define CLIP_MAX 256

void clip_set(const char *text);
const char *clip_get(void);

#endif /* RIGA_CORE_CLIP_H */