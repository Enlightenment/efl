#ifndef EVAS_BENCH_H_
#define EVAS_BENCH_H_

#include "eina_benchmark.h"

void evas_bench_loader(Eina_Benchmark *bench);
void evas_bench_saver(Eina_Benchmark *bench);
void evas_bench_textgrid(Eina_Benchmark *bench);
void evas_bench_map(Eina_Benchmark *bench);
void evas_bench_buffer_damage(Eina_Benchmark *bench);
void evas_bench_vg_gradient(Eina_Benchmark *bench);

#endif

