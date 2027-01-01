#ifndef FICHERO_GPU_H
#define FICHERO_GPU_H
#include "definitions.h"

// Este fichero también lo compila g++ (lo incluye main.cpp): aquí solo puede
// haber declaraciones normales de C++, nada de CUDA.

// Desglose de la versión CUDA, en segundos. El total lo mide main con wtime(),
// y lo que falta hasta él son las reservas y liberaciones de memoria.
typedef struct {
	double t_cpu_gpu;	// copia de los datos a la GPU
	double t_kernel;	// cálculo
	double t_gpu_cpu;	// copia del resultado a la CPU
} TiemposGPU;

// Prepara la GPU y comprueba el tamaño de bloque. Se llama una vez, antes de
// medir (decisión 22)
void inicializar_GPU(TYPE_DATA tam_bloque);
// Un hilo de GPU por cada par (punto, derivada), en bloques de tam_bloque hilos.
// vecinos es VECINOS_MISMO_PUNTO o VECINOS_MISMA_DERIVADA
type_data *ejecucion_GPU(const Polinomios *g, const Puntos *pts, TYPE_DATA tam_bloque, int vecinos, TiemposGPU *tiempos);

#endif
