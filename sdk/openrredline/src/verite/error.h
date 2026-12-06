/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_ERROR_H
#define OPENRREDLINE_ERROR_H

#include <openrredline/verite.h>

v_error rr_report_error(v_handle handle, v_routine routine, v_error error, int detail);

#endif
