#ifndef FAKE_DRM_H
# define FAKE_DRM_H

/* A stand-in for libdrm.so.2 and for the card behind it, with one crtc and
 * the kernel's rule for DRM master: who opens the card while it has no master
 * becomes its master, until it drops that or closes the card. */

/* the card as another process has it, or not: a display server */
void fake_drm_other_master_set(int is_master);

/* opens the card, as open() on its node does */
int fake_drm_card_open(void);

int fake_drm_card_opens(void);
int fake_drm_vblanks_asked(void);

/* 1 when a file descriptor from fake_drm_card_open() is the master */
int fake_drm_is_ours(void);

#endif
