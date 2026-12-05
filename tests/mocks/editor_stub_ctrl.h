#ifndef LABCHECK_EDITOR_STUB_CTRL_H
#define LABCHECK_EDITOR_STUB_CTRL_H

#include "editor.h"

#include <stdbool.h>

typedef enum {
    EDITOR_STUB_WRITE_CODE = 0,
    EDITOR_STUB_NO_CHANGE,
    EDITOR_STUB_NONZERO_EMPTY,
    EDITOR_STUB_SIGNAL,
    EDITOR_STUB_EXEC_FAIL
} EditorStubMode;

void editor_stub_reset(void);
void editor_stub_set_mode(EditorStubMode mode, const char *code_to_write);
int editor_stub_open_calls(void);
int editor_stub_suspend_balance_at_open(void);

#endif /* LABCHECK_EDITOR_STUB_CTRL_H */
