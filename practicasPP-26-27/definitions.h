#ifndef _DEFINITIONS_H
#define _DEFINITIONS_H
#include "type.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dirent.h>
#include <iostream>
#include <iomanip>
#include <cfloat>
#include <limits>


//#define BLOCK_SIZE 512
//#define BLOCK_64 64
//#define BLOCK_SM 64
//#define BLOCK_128 128
//#define BLOCK_256 256

// Conjunto de polinomios en N variables, guardado como struct de arrays densos
// (decisiones 4 y 7 de DECISIONES.md). Guarda las K funciones de entrada y,
// desde A2, también sus derivadas parciales.
// Los monomios de todos los polinomios van seguidos en memoria: el polinomio k
// ocupa los monomios inicio[k] .. inicio[k+1]-1. Así el conjunto entero pasa a
// la GPU con tres copias, sin punteros anidados.
typedef struct {
	TYPE_DATA num_variables;	// N
	TYPE_DATA num_polinomios;	// K
	TYPE_DATA num_monomios;		// total de monomios de todos los polinomios
	TYPE_DATA *inicio;		// [num_polinomios + 1]
	type_data *coef;		// [num_monomios]
	int *exp;			// [num_monomios * N]: exp[i*N + j] = exponente de la variable j en el monomio i
} Polinomios;

// Puntos donde se evalúa el gradiente: P filas de N coordenadas.
typedef struct {
	TYPE_DATA num_puntos;		// P
	TYPE_DATA num_variables;	// N
	type_data *coord;		// [num_puntos * N]: coord[p*N + j] = valor de la variable j en el punto p
} Puntos;

/*typedef struct prop_devices
{
	bool busy;
	TYPE_DATA id;
}GPU;*/

#define MAX_CADENA 1024
#define MAX_LINE 16384

// Parámetros del generador de casos (opción -g de main.cpp, decisión 11)
typedef struct {
	TYPE_DATA num_variables;	// N
	TYPE_DATA num_funciones;	// K
	TYPE_DATA monomios_por_funcion;	// M
	TYPE_DATA num_puntos;		// P
	TYPE_DATA vars_por_monomio;	// s: variables distintas en cada monomio
	unsigned int semilla;		// misma semilla, mismo caso
} ParametrosGenerador;

// Rangos de los casos generados: exponentes pequeños y valores en [-1, 1]
// para que las potencias no desborden un float (decisión 9)
#define EXPONENTE_MAXIMO_GENERADO 3
#define VALOR_MAXIMO_GENERADO 1.0

// Modos de ejecución (opción -m de main.cpp)
#define MODO_SECUENCIAL 0
#define MODO_OPENMP 1
#define MODO_GPU 2

// Valores por defecto de las opciones -t y -b de main.cpp
#define HILOS_POR_DEFECTO 1
#define TAM_BLOQUE_POR_DEFECTO 64

// Qué comparten los hilos vecinos en la GPU (opción -k, decisiones 20 y 23).
// Por defecto, la derivada: con bloques de 64 es lo más rápido en luna
#define VECINOS_MISMO_PUNTO 0
#define VECINOS_MISMA_DERIVADA 1
#define VECINOS_POR_DEFECTO VECINOS_MISMA_DERIVADA

// Error máximo admitido al comparar con la versión secuencial (opción -r).
// Un float tiene unas 7 cifras, y cada suma acumula redondeo (decisión 5)
#define TOLERANCIA 1e-4

#define BYTES_POR_MB (1024.0 * 1024.0)
#endif
