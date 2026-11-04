#!/bin/bash
# Barridos de medición de la práctica. Se ejecutan en luna desde practicasPP-26-27:
#     ./example_run.sh calibracion
# Cada ejecución del programa añade una fila al CSV con -c (decisión 12), y
# este script repite cada configuración las veces indicadas.

EJECUTABLE=./fichero_ejecutable
DIR_RESULTADOS=resultados
SEMILLA=7		# la misma en todas las medidas: los casos son reproducibles
VARS_POR_MONOMIO=4	# s

# medir CSV REPETICIONES MODO HILOS N K M P
medir() {
	local csv=$1 reps=$2 modo=$3 hilos=$4 n=$5 k=$6 m=$7 p=$8
	local r
	for ((r = 1; r <= reps; r++)); do
		$EJECUTABLE -g $n,$k,$m,$p,$VARS_POR_MONOMIO,$SEMILLA -m $modo -t $hilos -c $csv > /dev/null || exit 1
	done
}

mkdir -p $DIR_RESULTADOS
case "$1" in
	calibracion)
		# Una ejecución secuencial por tamaño, con pocos puntos, para estimar
		# el tiempo por punto y elegir después los tamaños de referencia.
		# El gradiente ocupa unos s*M*N*4 bytes: ~1.6 MB, ~14 MB y ~160 MB.
		CSV=$DIR_RESULTADOS/calibracion.csv
		rm -f $CSV
		#     csv  reps modo hilos N    K M     P
		medir $CSV 1    0    1     100  1 1000  200
		medir $CSV 1    0    1     300  1 3000  20
		medir $CSV 1    0    1     1000 1 10000 5
		cat $CSV
		;;
	*)
		echo "Uso: $0 calibracion"
		exit 1
		;;
esac
