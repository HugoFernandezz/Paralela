#include "definitions.h"
#include "wtime.h"
#include "type.h"
#include "fichero_common.h"

// PASO 3, versión secuencial: es la referencia con la que se validan las
// versiones OpenMP y CUDA.
// Evalúa en cada punto las K·N derivadas parciales de g (decisión 8), con los
// bucles en el orden punto → derivada → monomio (decisión 10).
// Devuelve resultado[P * K*N], con un punto por fila:
//     resultado[p*K*N + d] = valor de la derivada d (= k*N + j) en el punto p
type_data *ejecucion_CPU(const Polinomios *g, const Puntos *pts)
{
	TYPE_DATA N = g->num_variables, D = g->num_polinomios, P = pts->num_puntos, p, d, r;
	type_data *resultado = (type_data *) reservar_memoria(P * D * sizeof(type_data), "el resultado");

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
