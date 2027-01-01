#ifndef _TYPE_H_
#define _TYPE_H_

// Tipo de los cálculos (decisión 5): float, o double si se compila con
//     make clean && make EXTRA_CCFLAGS=-DDATOS_DOUBLE
#ifdef DATOS_DOUBLE
typedef double type_data;
#else
typedef float type_data;
#endif
typedef float type_time;
typedef unsigned long int TYPE_DATA;
typedef short int type_short;

#endif
