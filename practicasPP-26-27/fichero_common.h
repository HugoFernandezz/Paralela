#ifndef _MULTISERIES_COMMON_H_
#define _MULTISERIES_COMMON_H_
#include <stdio.h>
#include <stdlib.h>
#include <iostream>
#include <fstream>
#include <cstring>
#include <math.h>
#include <time.h>
#include <ostream>
#include <iomanip>
#include "definitions.h"

// memoria
extern void *reservar_memoria(size_t bytes, const char *que);
extern void liberar_polinomios(Polinomios *p);
extern void liberar_puntos(Puntos *p);
extern size_t bytes_polinomios(const Polinomios *p);
// lectura de la entrada
extern void leer_entrada(const char *fichero, Polinomios *funciones, Puntos *puntos);
// generador de casos (opción -g)
extern void leer_parametros_generador(const char *texto, ParametrosGenerador *gen);
extern void generar_entrada(const ParametrosGenerador *gen, Polinomios *funciones, Puntos *puntos);
// derivación simbólica (PASO 1 y PASO 2)
extern void derivar(const Polinomios *f, Polinomios *g);
// validación de las versiones paralelas (opción -r)
extern int comparar_resultados(const type_data *referencia, const type_data *resultado, TYPE_DATA total);
// impresión legible
extern void imprimir_polinomio(const Polinomios *p, TYPE_DATA k);
extern void imprimir_funciones(const Polinomios *f);
extern void imprimir_puntos(const Puntos *pts);
extern void imprimir_paso1(const Polinomios *f, const Polinomios *g);
extern void imprimir_paso2(const Polinomios *f, const Polinomios *g);
extern void imprimir_paso3(const Polinomios *f, const Puntos *pts, const type_data *resultado);

// nvcc necesita que se le diga qué funciones se compilan también para la GPU;
// g++ no conoce esas palabras, así que para él la macro queda vacía.
#ifdef __CUDACC__
#define CPU_Y_GPU __host__ __device__
#else
#define CPU_Y_GPU
#endif

// Valor del monomio r de p en el punto x: coef · x_1^e_1 · ... · x_N^e_N.
// Las potencias se calculan multiplicando (decisión 9): un exponente 0 no
// multiplica, aunque hay que leerlo igual que los demás. Está aquí, como static inline, para que el compilador la
// integre en el bucle del paso 3 en las tres versiones: secuencial, OpenMP y CUDA.
CPU_Y_GPU static inline type_data valor_monomio(const Polinomios *p, TYPE_DATA r, const type_data *x)
{
	TYPE_DATA N = p->num_variables, l;
	const int *e = &p->exp[r * N];
	type_data valor = p->coef[r];
	int t;

	for (l = 0; l < N; l++)
		for (t = 0; t < e[l]; t++)
			valor *= x[l];
	return valor;
}

#endif /* COMMON_H_ */
