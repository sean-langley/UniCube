// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef UC_SSH_KEYS_H
#define UC_SSH_KEYS_H

/* Reconcile only the controller-owned block of a Dropbear key file. */
int uc_ssh_keys_apply(const char *config, const char *path);

#endif
