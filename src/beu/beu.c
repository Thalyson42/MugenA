#include "beu.h"

static int s_active;

int Beu_IsActive(void)
{
    return s_active;
}

void Beu_SetActive(int active)
{
    s_active = active != 0;
}
