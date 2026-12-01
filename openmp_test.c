#include <stdio.h>
#include <omp.h>

int main(void)
{
    printf("Version OpenMP : %d\n", _OPENMP);
    printf("Nombre maximal de threads : %d\n", omp_get_max_threads());
    return 0;
}
