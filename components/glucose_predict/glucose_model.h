#pragma once
/* 自动生成。XGBoost 导出推理函数。
 * 输入数组顺序（7 维）: scene, hr, spo2, to, ta, rh1, rh2
 * m2cgen 单输出回归签名: double score(double *input);
 */
double score(double *input);
