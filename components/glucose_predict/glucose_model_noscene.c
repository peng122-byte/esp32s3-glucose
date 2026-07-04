/* === 自动生成 by tools/train_glucose.py —— 请勿手改 === */
/* 输入特征顺序: hr, spo2, to, ta, rh1, rh2 */

#include "glucose_model_noscene.h"

double score_noscene(double * input) {
    double var0;
    if (input[5] < 48.1) {
        var0 = 6.0159984;
    } else {
        if (input[3] < 26.73) {
            var0 = 2.5617764;
        } else {
            if (input[4] < 84.8) {
                var0 = -2.5233104;
            } else {
                var0 = -0.16008179;
            }
        }
    }
    double var1;
    if (input[5] < 49.2) {
        var1 = 5.1617966;
    } else {
        if (input[4] < 84.8) {
            if (input[5] < 56.5) {
                var1 = -3.1580327;
            } else {
                var1 = 0.5521668;
            }
        } else {
            if (input[4] < 88.0) {
                var1 = -0.15802695;
            } else {
                var1 = 2.250846;
            }
        }
    }
    double var2;
    if (input[5] < 48.1) {
        var2 = 4.4324737;
    } else {
        if (input[3] < 26.73) {
            var2 = 2.1152642;
        } else {
            if (input[2] < 36.55) {
                var2 = -3.026335;
            } else {
                var2 = -0.5642704;
            }
        }
    }
    double var3;
    if (input[5] < 49.2) {
        if (input[2] < 34.77) {
            var3 = -2.2677796;
        } else {
            if (input[2] < 36.33) {
                var3 = 1.1646035;
            } else {
                var3 = 4.0358977;
            }
        }
    } else {
        if (input[4] < 84.8) {
            if (input[5] < 56.4) {
                var3 = -2.3692667;
            } else {
                var3 = 0.49921983;
            }
        } else {
            if (input[2] < 37.29) {
                var3 = 1.0591668;
            } else {
                var3 = -1.4305739;
            }
        }
    }
    double var4;
    if (input[5] < 49.2) {
        if (input[2] < 34.77) {
            var4 = -2.0976963;
        } else {
            if (input[0] < 166.0) {
                var4 = 3.5228887;
            } else {
                var4 = 0.99691087;
            }
        }
    } else {
        if (input[3] < 26.73) {
            var4 = 1.8423598;
        } else {
            if (input[2] < 37.91) {
                var4 = -1.7683823;
            } else {
                var4 = 0.30368662;
            }
        }
    }
    double var5;
    if (input[5] < 48.1) {
        if (input[2] < 36.33) {
            var5 = 0.8130421;
        } else {
            var5 = 2.916232;
        }
    } else {
        if (input[3] < 28.72) {
            if (input[3] < 26.73) {
                var5 = 1.6280574;
            } else {
                var5 = -1.3772088;
            }
        } else {
            if (input[0] < 100.0) {
                var5 = 2.1803384;
            } else {
                var5 = -1.0708815;
            }
        }
    }
    double var6;
    if (input[5] < 49.2) {
        if (input[2] < 34.77) {
            var6 = -1.8370783;
        } else {
            if (input[0] < 166.0) {
                var6 = 2.6121094;
            } else {
                var6 = 0.7034249;
            }
        }
    } else {
        if (input[4] < 84.8) {
            if (input[5] < 56.5) {
                var6 = -1.6830344;
            } else {
                var6 = 0.9052902;
            }
        } else {
            if (input[2] < 37.61) {
                var6 = 1.0311488;
            } else {
                var6 = -1.2454398;
            }
        }
    }
    double var7;
    if (input[5] < 50.0) {
        if (input[2] < 36.55) {
            if (input[0] < 75.0) {
                var7 = -0.38670734;
            } else {
                var7 = -1.6992972;
            }
        } else {
            if (input[0] < 166.0) {
                var7 = 2.2817137;
            } else {
                var7 = 0.6506676;
            }
        }
    } else {
        if (input[5] < 54.4) {
            if (input[3] < 27.94) {
                var7 = -0.5930921;
            } else {
                var7 = -2.9078193;
            }
        } else {
            if (input[0] < 75.0) {
                var7 = -0.95622534;
            } else {
                var7 = 0.75777143;
            }
        }
    }
    double var8;
    if (input[5] < 50.0) {
        if (input[2] < 36.55) {
            if (input[0] < 83.0) {
                var8 = -1.2863693;
            } else {
                var8 = 0.6836026;
            }
        } else {
            if (input[2] < 37.67) {
                var8 = 1.3434731;
            } else {
                var8 = 2.3404884;
            }
        }
    } else {
        if (input[3] < 27.84) {
            if (input[3] < 27.61) {
                var8 = -0.24648587;
            } else {
                var8 = 1.585681;
            }
        } else {
            if (input[5] < 53.5) {
                var8 = -2.7633843;
            } else {
                var8 = -0.09021149;
            }
        }
    }
    double var9;
    if (input[5] < 50.0) {
        if (input[2] < 34.77) {
            var9 = -1.4753723;
        } else {
            if (input[2] < 37.67) {
                var9 = 0.9928081;
            } else {
                var9 = 1.9831214;
            }
        }
    } else {
        if (input[4] < 88.0) {
            if (input[3] < 27.84) {
                var9 = -0.09478403;
            } else {
                var9 = -1.3878878;
            }
        } else {
            if (input[0] < 88.0) {
                var9 = 2.1380053;
            } else {
                var9 = -0.47199956;
            }
        }
    }
    double var10;
    if (input[3] < 28.72) {
        if (input[0] < 71.0) {
            if (input[3] < 26.65) {
                var10 = 0.82876027;
            } else {
                var10 = -1.9711087;
            }
        } else {
            if (input[3] < 27.84) {
                var10 = 0.4887136;
            } else {
                var10 = -0.98977596;
            }
        }
    } else {
        if (input[0] < 107.0) {
            if (input[3] < 28.93) {
                var10 = 0.64165694;
            } else {
                var10 = 1.6654482;
            }
        } else {
            var10 = -0.33490562;
        }
    }
    double var11;
    if (input[3] < 28.72) {
        if (input[3] < 27.84) {
            if (input[4] < 81.9) {
                var11 = -0.49611416;
            } else {
                var11 = 0.8712614;
            }
        } else {
            if (input[1] < 100.0) {
                var11 = -1.3591604;
            } else {
                var11 = 1.291374;
            }
        }
    } else {
        if (input[0] < 107.0) {
            if (input[3] < 28.93) {
                var11 = 0.49348527;
            } else {
                var11 = 1.5316112;
            }
        } else {
            var11 = -0.30978757;
        }
    }
    double var12;
    if (input[3] < 28.42) {
        if (input[0] < 83.0) {
            if (input[2] < 37.91) {
                var12 = -1.275753;
            } else {
                var12 = 0.40112874;
            }
        } else {
            if (input[3] < 27.81) {
                var12 = 0.93439335;
            } else {
                var12 = -1.4342847;
            }
        }
    } else {
        if (input[4] < 87.4) {
            if (input[0] < 107.0) {
                var12 = 1.4451331;
            } else {
                var12 = -0.28655377;
            }
        } else {
            if (input[0] < 71.0) {
                var12 = -1.0601001;
            } else {
                var12 = 0.7953836;
            }
        }
    }
    double var13;
    if (input[2] < 37.91) {
        if (input[2] < 37.61) {
            if (input[4] < 84.8) {
                var13 = -0.5958283;
            } else {
                var13 = 0.70148146;
            }
        } else {
            if (input[5] < 50.8) {
                var13 = -0.0709961;
            } else {
                var13 = -2.0817337;
            }
        }
    } else {
        if (input[3] < 27.47) {
            if (input[2] < 38.59) {
                var13 = -1.2291956;
            } else {
                var13 = 0.7398989;
            }
        } else {
            if (input[0] < 71.0) {
                var13 = -0.017219353;
            } else {
                var13 = 1.8971812;
            }
        }
    }
    double var14;
    if (input[5] < 48.1) {
        if (input[2] < 37.67) {
            if (input[2] < 37.61) {
                var14 = 0.739777;
            } else {
                var14 = 0.23826829;
            }
        } else {
            if (input[3] < 29.28) {
                var14 = 1.177174;
            } else {
                var14 = 0.4596222;
            }
        }
    } else {
        if (input[3] < 26.73) {
            if (input[3] < 26.37) {
                var14 = 0.44863376;
            } else {
                var14 = 1.6124314;
            }
        } else {
            if (input[3] < 27.18) {
                var14 = -1.622728;
            } else {
                var14 = -0.022603689;
            }
        }
    }
    double var15;
    if (input[3] < 28.42) {
        if (input[2] < 37.91) {
            if (input[5] < 58.0) {
                var15 = -0.40017992;
            } else {
                var15 = -2.7033646;
            }
        } else {
            if (input[3] < 27.47) {
                var15 = -0.3600664;
            } else {
                var15 = 1.2290118;
            }
        }
    } else {
        if (input[5] < 59.1) {
            if (input[3] < 28.56) {
                var15 = -0.33516273;
            } else {
                var15 = 0.74624634;
            }
        } else {
            var15 = 1.9478022;
        }
    }
    double var16;
    if (input[2] < 36.57) {
        if (input[0] < 62.0) {
            if (input[1] < 99.0) {
                var16 = 0.2760853;
            } else {
                var16 = 1.6172853;
            }
        } else {
            if (input[5] < 54.0) {
                var16 = -1.9209374;
            } else {
                var16 = -0.11756839;
            }
        }
    } else {
        if (input[0] < 71.0) {
            if (input[1] < 99.0) {
                var16 = 0.9330609;
            } else {
                var16 = -1.862191;
            }
        } else {
            if (input[2] < 36.77) {
                var16 = 2.597046;
            } else {
                var16 = 0.3617756;
            }
        }
    }
    double var17;
    if (input[0] < 83.0) {
        if (input[4] < 85.0) {
            if (input[2] < 37.91) {
                var17 = -1.2600005;
            } else {
                var17 = 0.689811;
            }
        } else {
            if (input[2] < 35.05) {
                var17 = -0.95431685;
            } else {
                var17 = 0.90815073;
            }
        }
    } else {
        if (input[3] < 27.81) {
            if (input[3] < 27.64) {
                var17 = 0.508682;
            } else {
                var17 = 2.5224993;
            }
        } else {
            if (input[3] < 28.29) {
                var17 = -1.0835974;
            } else {
                var17 = 0.63089705;
            }
        }
    }
    double var18;
    if (input[3] < 26.73) {
        if (input[5] < 54.5) {
            if (input[0] < 42.0) {
                var18 = 0.43611604;
            } else {
                var18 = 0.07837601;
            }
        } else {
            var18 = 1.5087782;
        }
    } else {
        if (input[3] < 27.24) {
            if (input[1] < 87.0) {
                var18 = 1.72181;
            } else {
                var18 = -1.1886959;
            }
        } else {
            if (input[0] < 71.0) {
                var18 = -0.61595815;
            } else {
                var18 = 0.32559806;
            }
        }
    }
    double var19;
    if (input[4] < 87.9) {
        if (input[0] < 71.0) {
            if (input[0] < 62.0) {
                var19 = -0.24579588;
            } else {
                var19 = -1.572636;
            }
        } else {
            if (input[4] < 87.8) {
                var19 = 0.15710033;
            } else {
                var19 = -2.54247;
            }
        }
    } else {
        if (input[4] < 94.3) {
            if (input[0] < 88.0) {
                var19 = 1.6546892;
            } else {
                var19 = -0.36841205;
            }
        } else {
            var19 = -0.96713334;
        }
    }
    double var20;
    if (input[5] < 61.7) {
        if (input[0] < 88.0) {
            if (input[4] < 87.8) {
                var20 = -0.41989505;
            } else {
                var20 = 1.0789882;
            }
        } else {
            if (input[4] < 87.8) {
                var20 = 0.61255604;
            } else {
                var20 = -1.4245701;
            }
        }
    } else {
        var20 = -2.1767113;
    }
    double var21;
    if (input[5] < 52.5) {
        if (input[5] < 52.4) {
            if (input[2] < 35.29) {
                var21 = -1.0418184;
            } else {
                var21 = 0.41801152;
            }
        } else {
            var21 = 2.582809;
        }
    } else {
        if (input[5] < 53.7) {
            if (input[3] < 26.65) {
                var21 = 0.14316598;
            } else {
                var21 = -2.0769348;
            }
        } else {
            if (input[5] < 61.7) {
                var21 = 0.058206793;
            } else {
                var21 = -1.9590402;
            }
        }
    }
    double var22;
    if (input[5] < 64.7) {
        if (input[5] < 61.7) {
            if (input[0] < 71.0) {
                var22 = -0.52921236;
            } else {
                var22 = 0.17201394;
            }
        } else {
            var22 = -1.7631364;
        }
    } else {
        var22 = 1.9804517;
    }
    double var23;
    if (input[5] < 64.7) {
        if (input[5] < 50.1) {
            if (input[2] < 34.77) {
                var23 = -0.91028714;
            } else {
                var23 = 0.44412288;
            }
        } else {
            if (input[3] < 27.84) {
                var23 = 0.015760895;
            } else {
                var23 = -0.9384075;
            }
        }
    } else {
        var23 = 1.8319176;
    }
    double var24;
    if (input[4] < 89.5) {
        if (input[5] < 55.3) {
            if (input[5] < 52.5) {
                var24 = 0.19965088;
            } else {
                var24 = -0.7721795;
            }
        } else {
            if (input[2] < 37.29) {
                var24 = 0.88648;
            } else {
                var24 = -0.27989846;
            }
        }
    } else {
        var24 = 1.883777;
    }
    double var25;
    if (input[5] < 64.7) {
        if (input[5] < 61.7) {
            if (input[0] < 88.0) {
                var25 = -0.21180807;
            } else {
                var25 = 0.3332597;
            }
        } else {
            var25 = -1.4649918;
        }
    } else {
        var25 = 1.6280377;
    }
    double var26;
    if (input[2] < 37.91) {
        if (input[2] < 37.29) {
            if (input[4] < 84.8) {
                var26 = -0.28034666;
            } else {
                var26 = 0.4910837;
            }
        } else {
            if (input[5] < 52.4) {
                var26 = -0.32478756;
            } else {
                var26 = -1.660927;
            }
        }
    } else {
        if (input[3] < 27.54) {
            if (input[2] < 38.59) {
                var26 = -0.5799552;
            } else {
                var26 = 1.073372;
            }
        } else {
            if (input[5] < 50.1) {
                var26 = 0.52431774;
            } else {
                var26 = 1.7670957;
            }
        }
    }
    double var27;
    if (input[0] < 71.0) {
        if (input[0] < 62.0) {
            if (input[3] < 28.14) {
                var27 = -0.20548758;
            } else {
                var27 = 0.8579495;
            }
        } else {
            if (input[4] < 75.6) {
                var27 = -0.34508744;
            } else {
                var27 = -1.5496792;
            }
        }
    } else {
        if (input[4] < 82.0) {
            if (input[0] < 83.0) {
                var27 = -0.8202848;
            } else {
                var27 = -0.018197918;
            }
        } else {
            if (input[2] < 36.57) {
                var27 = -0.5203546;
            } else {
                var27 = 0.970233;
            }
        }
    }
    double var28;
    if (input[3] < 27.81) {
        if (input[3] < 27.61) {
            if (input[2] < 36.33) {
                var28 = 0.36775666;
            } else {
                var28 = -0.39083645;
            }
        } else {
            if (input[5] < 50.1) {
                var28 = -0.001760788;
            } else {
                var28 = 1.8137015;
            }
        }
    } else {
        if (input[3] < 28.28) {
            if (input[0] < 100.0) {
                var28 = -1.0949434;
            } else {
                var28 = 0.95389104;
            }
        } else {
            if (input[5] < 63.5) {
                var28 = 0.0628335;
            } else {
                var28 = 1.3963366;
            }
        }
    }
    double var29;
    if (input[0] < 71.0) {
        if (input[3] < 27.36) {
            if (input[2] < 36.45) {
                var29 = 0.44956696;
            } else {
                var29 = -0.42431718;
            }
        } else {
            if (input[3] < 28.56) {
                var29 = -1.1637679;
            } else {
                var29 = 0.63365597;
            }
        }
    } else {
        if (input[4] < 82.0) {
            if (input[0] < 100.0) {
                var29 = -0.46226454;
            } else {
                var29 = 0.418625;
            }
        } else {
            if (input[2] < 36.57) {
                var29 = -0.49128172;
            } else {
                var29 = 0.7498946;
            }
        }
    }
    double var30;
    if (input[4] < 89.5) {
        if (input[5] < 55.5) {
            if (input[5] < 50.7) {
                var30 = 0.26588845;
            } else {
                var30 = -0.28173095;
            }
        } else {
            if (input[0] < 107.0) {
                var30 = 0.47457924;
            } else {
                var30 = -1.2737292;
            }
        }
    } else {
        var30 = 1.6332009;
    }
    double var31;
    if (input[3] < 26.73) {
        if (input[3] < 26.37) {
            if (input[2] < 34.89) {
                var31 = 0.074027635;
            } else {
                var31 = 0.27082586;
            }
        } else {
            var31 = 1.4530247;
        }
    } else {
        if (input[3] < 26.74) {
            var31 = -1.9808517;
        } else {
            if (input[4] < 86.4) {
                var31 = -0.21887198;
            } else {
                var31 = 0.53765863;
            }
        }
    }
    double var32;
    if (input[2] < 37.29) {
        if (input[5] < 55.7) {
            if (input[5] < 52.5) {
                var32 = 0.6117598;
            } else {
                var32 = -0.37045756;
            }
        } else {
            if (input[0] < 83.0) {
                var32 = 0.3234459;
            } else {
                var32 = 1.3401201;
            }
        }
    } else {
        if (input[2] < 37.51) {
            if (input[0] < 88.0) {
                var32 = -2.002048;
            } else {
                var32 = 0.0053153993;
            }
        } else {
            if (input[3] < 28.67) {
                var32 = -0.2699694;
            } else {
                var32 = 0.47462678;
            }
        }
    }
    double var33;
    if (input[4] < 83.1) {
        if (input[4] < 82.6) {
            if (input[3] < 27.15) {
                var33 = 0.5209609;
            } else {
                var33 = -0.11158292;
            }
        } else {
            if (input[0] < 37.0) {
                var33 = -0.06605759;
            } else {
                var33 = 1.9050003;
            }
        }
    } else {
        if (input[4] < 84.8) {
            if (input[2] < 36.41) {
                var33 = -1.9341235;
            } else {
                var33 = -0.45041525;
            }
        } else {
            if (input[5] < 51.5) {
                var33 = -1.0550107;
            } else {
                var33 = 0.18922018;
            }
        }
    }
    double var34;
    if (input[3] < 27.05) {
        if (input[5] < 51.5) {
            if (input[3] < 26.84) {
                var34 = -0.46749344;
            } else {
                var34 = -0.083853155;
            }
        } else {
            if (input[3] < 26.37) {
                var34 = 0.14888611;
            } else {
                var34 = 1.005027;
            }
        }
    } else {
        if (input[3] < 27.24) {
            if (input[4] < 83.5) {
                var34 = -0.49876952;
            } else {
                var34 = -1.9842963;
            }
        } else {
            if (input[3] < 27.36) {
                var34 = 1.3826282;
            } else {
                var34 = 0.02847922;
            }
        }
    }
    double var35;
    if (input[4] < 83.1) {
        if (input[4] < 82.6) {
            if (input[5] < 58.9) {
                var35 = -0.13304092;
            } else {
                var35 = 0.94201046;
            }
        } else {
            if (input[0] < 37.0) {
                var35 = -0.063239485;
            } else {
                var35 = 1.6093997;
            }
        }
    } else {
        if (input[2] < 37.27) {
            if (input[4] < 84.8) {
                var35 = -1.1412287;
            } else {
                var35 = 0.3632931;
            }
        } else {
            if (input[2] < 37.83) {
                var35 = -1.2622035;
            } else {
                var35 = 0.27502272;
            }
        }
    }
    double var36;
    if (input[3] < 27.24) {
        if (input[3] < 26.73) {
            if (input[4] < 83.1) {
                var36 = 0.90986794;
            } else {
                var36 = 0.032011606;
            }
        } else {
            if (input[4] < 83.5) {
                var36 = -0.16488992;
            } else {
                var36 = -1.8659576;
            }
        }
    } else {
        if (input[4] < 87.6) {
            if (input[2] < 36.53) {
                var36 = -0.69597304;
            } else {
                var36 = 0.09721338;
            }
        } else {
            if (input[3] < 27.81) {
                var36 = 1.8871464;
            } else {
                var36 = -0.3041787;
            }
        }
    }
    double var37;
    if (input[2] < 37.29) {
        if (input[3] < 27.84) {
            if (input[5] < 56.8) {
                var37 = 0.28946757;
            } else {
                var37 = 1.4041063;
            }
        } else {
            if (input[3] < 28.18) {
                var37 = -0.69107217;
            } else {
                var37 = 0.17917629;
            }
        }
    } else {
        if (input[2] < 37.91) {
            if (input[5] < 52.4) {
                var37 = -0.2231899;
            } else {
                var37 = -1.1881745;
            }
        } else {
            if (input[3] < 27.47) {
                var37 = -0.4361158;
            } else {
                var37 = 0.5149569;
            }
        }
    }
    double var38;
    if (input[1] < 96.0) {
        if (input[0] < 100.0) {
            if (input[3] < 26.37) {
                var38 = 0.13526917;
            } else {
                var38 = 1.1782211;
            }
        } else {
            var38 = 0.012195969;
        }
    } else {
        if (input[4] < 85.6) {
            if (input[4] < 85.1) {
                var38 = -0.0071313363;
            } else {
                var38 = 1.4949894;
            }
        } else {
            if (input[4] < 87.9) {
                var38 = -0.7345551;
            } else {
                var38 = 0.1563077;
            }
        }
    }
    double var39;
    if (input[4] < 89.5) {
        if (input[5] < 64.7) {
            if (input[5] < 61.3) {
                var39 = -0.021726526;
            } else {
                var39 = -1.0839089;
            }
        } else {
            var39 = 1.0155047;
        }
    } else {
        var39 = 0.99583936;
    }
    return 112.86168224299064 + (var0 + var1 + var2 + var3 + var4 + var5 + var6 + var7 + var8 + var9 + var10 + var11 + var12 + var13 + var14 + var15 + var16 + var17 + var18 + var19 + var20 + var21 + var22 + var23 + var24 + var25 + var26 + var27 + var28 + var29 + var30 + var31 + var32 + var33 + var34 + var35 + var36 + var37 + var38 + var39);
}
