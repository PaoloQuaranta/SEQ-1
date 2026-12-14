/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* SEQ-1 stub: legacy stock groovebox demo presets are unused. */
#include "instrument.h"

const char *groove_factory_name(unsigned index)
{
    (void)index;
    return "SEQ-1";
}

int groove_factory_build(unsigned index, struct groove_project *project)
{
    (void)index;
    (void)project;
    return -1;
}
