#ifndef _FICHERO_OMP_H_
#define _FICHERO_OMP_H_
#include "definitions.h"

// Un nivel: th hilos se reparten los puntos
type_data *ejecucion_OMP(const Polinomios *g, const Puntos *pts, TYPE_DATA th);
// Dos niveles: th_externo hilos para los puntos, th_interno por punto para las derivadas
type_data *ejecucion_OMP_anidado(const Polinomios *g, const Puntos *pts, TYPE_DATA th_externo, TYPE_DATA th_interno);
// collapse(2): th hilos se reparten los pares (punto, derivada)
type_data *ejecucion_OMP_collapse(const Polinomios *g, const Puntos *pts, TYPE_DATA th);
#endif
