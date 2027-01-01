#include "definitions.h"
#include "wtime.h"
#include "type.h"
#include "fichero_common.h"
#include "fichero_omp.h"
#include <omp.h>

// PASO 3, versiones OpenMP. Las tres son copias de ejecucion_CPU() con
// directivas (decisión 17) y devuelven el mismo array: resultado[P * K*N].
//
// Sistemas de K funciones (decisión 25): el bucle de d recorre las K·N derivadas
// del Jacobiano, con d = k*N + j para la función k y la variable j. Así todo el
// sistema se reparte en la misma región paralela, y con K = 1 es el gradiente.
//
// Común a las tres:
// - default(none) obliga a decir de cada variable si es compartida o privada:
//   si se olvida una, el programa no compila.
// - g, pts y los tamaños se comparten porque solo se leen. resultado se comparte
//   porque cada hilo escribe en posiciones distintas: no hace falta ni critical
//   ni reduction.
// - El índice de un bucle repartido es privado sin declararlo. x y suma también,
//   por estar declaradas dentro del bucle.
// - schedule(runtime) toma el reparto de la variable OMP_SCHEDULE (decisión 16).
// - Cada suma la hace entera un solo hilo y en el orden de la versión
//   secuencial, así que el redondeo es el mismo.

// Un nivel: los hilos se reparten los puntos (decisión 15). Cada hilo calcula
// las filas completas de resultado que le tocan.
type_data *ejecucion_OMP(const Polinomios *g, const Puntos *pts, TYPE_DATA th)
{
	TYPE_DATA N = g->num_variables, D = g->num_polinomios, P = pts->num_puntos, p, d, r;
	type_data *resultado = (type_data *) reservar_memoria(P * D * sizeof(type_data), "el resultado");

	// d y r están declaradas fuera: sin private, todos los hilos usarían las mismas
	#pragma omp parallel for num_threads((int) th) schedule(runtime) \
		default(none) shared(g, pts, resultado, N, D, P) private(d, r)
	for (p = 0; p < P; p++) {
		const type_data *x = &pts->coord[p * N];	// coordenadas del punto p
		for (d = 0; d < D; d++) {
			type_data suma = 0;
			for (r = g->inicio[d]; r < g->inicio[d + 1]; r++)
				suma += valor_monomio(g, r, x);
			resultado[p * D + d] = suma;
		}
	}
	return resultado;
}

// Dos niveles: th_externo hilos se reparten los puntos y, en cada punto, cada
// uno de ellos abre un equipo de th_interno hilos que se reparten las derivadas.
// El equipo interno se abre y se cierra una vez por punto.
type_data *ejecucion_OMP_anidado(const Polinomios *g, const Puntos *pts, TYPE_DATA th_externo, TYPE_DATA th_interno)
{
	TYPE_DATA N = g->num_variables, D = g->num_polinomios, P = pts->num_puntos, p, d, r;
	type_data *resultado = (type_data *) reservar_memoria(P * D * sizeof(type_data), "el resultado");

	// Por defecto solo hay un nivel activo: sin esto, cada equipo interno
	// tendría un único hilo
	omp_set_max_active_levels(2);

	#pragma omp parallel for num_threads((int) th_externo) schedule(runtime) \
		default(none) shared(g, pts, resultado, N, D, P, th_interno) private(d, r)
	for (p = 0; p < P; p++) {
		const type_data *x = &pts->coord[p * N];	// la comparte el equipo interno
		#pragma omp parallel for num_threads((int) th_interno) schedule(runtime) \
			default(none) shared(g, resultado, D, p, x) private(r)
		for (d = 0; d < D; d++) {
			type_data suma = 0;
			for (r = g->inicio[d]; r < g->inicio[d + 1]; r++)
				suma += valor_monomio(g, r, x);
			resultado[p * D + d] = suma;
		}
	}
	return resultado;
}

// Un solo equipo que se reparte los P·D pares (punto, derivada). collapse(2)
// une los dos bucles en uno, y para eso no puede haber nada entre ellos: por
// eso x se calcula dentro del bucle de derivadas.
type_data *ejecucion_OMP_collapse(const Polinomios *g, const Puntos *pts, TYPE_DATA th)
{
	TYPE_DATA N = g->num_variables, D = g->num_polinomios, P = pts->num_puntos, p, d, r;
	type_data *resultado = (type_data *) reservar_memoria(P * D * sizeof(type_data), "el resultado");

	#pragma omp parallel for collapse(2) num_threads((int) th) schedule(runtime) \
		default(none) shared(g, pts, resultado, N, D, P) private(r)
	for (p = 0; p < P; p++) {
		for (d = 0; d < D; d++) {
			const type_data *x = &pts->coord[p * N];	// coordenadas del punto p
			type_data suma = 0;
			for (r = g->inicio[d]; r < g->inicio[d + 1]; r++)
				suma += valor_monomio(g, r, x);
			resultado[p * D + d] = suma;
		}
	}
	return resultado;
}
