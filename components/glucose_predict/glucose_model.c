/* === 自动生成 by tools/train_glucose.py —— 请勿手改 === */
/* 输入特征顺序: scene, hr, spo2, to, ta, rh1, rh2 */

#include "glucose_model.h"

double score(double * input) {
    double var0;
    if (input[6] < 48.1) {
        var0 = 6.0159984;
    } else {
        if (input[4] < 26.73) {
            var0 = 2.5617764;
        } else {
            if (input[5] < 84.8) {
                var0 = -2.5233104;
            } else {
                var0 = -0.16008179;
            }
        }
    }
    double var1;
    if (input[6] < 49.2) {
        var1 = 5.1617966;
    } else {
        if (input[5] < 84.8) {
            if (input[6] < 56.5) {
                var1 = -3.1580327;
            } else {
                var1 = 0.5521668;
            }
        } else {
            if (input[0] < 1.0) {
                var1 = -3.0939305;
            } else {
                var1 = 1.0348421;
            }
        }
    }
    double var2;
    if (input[6] < 48.1) {
        var2 = 4.4324737;
    } else {
        if (input[4] < 26.73) {
            var2 = 2.071399;
        } else {
            if (input[3] < 36.55) {
                var2 = -3.0061007;
            } else {
                var2 = -0.5819742;
            }
        }
    }
    double var3;
    if (input[6] < 49.2) {
        if (input[0] < 1.0) {
            var3 = -2.2692971;
        } else {
            if (input[3] < 36.33) {
                var3 = 1.1646035;
            } else {
                var3 = 4.0361776;
            }
        }
    } else {
        if (input[5] < 84.8) {
            if (input[6] < 56.4) {
                var3 = -2.3683746;
            } else {
                var3 = 0.5019666;
            }
        } else {
            if (input[0] < 1.0) {
                var3 = -2.8936355;
            } else {
                var3 = 0.9584277;
            }
        }
    }
    double var4;
    if (input[6] < 49.2) {
        if (input[0] < 1.0) {
            var4 = -2.0991;
        } else {
            if (input[1] < 166.0) {
                var4 = 3.523147;
            } else {
                var4 = 0.9968903;
            }
        }
    } else {
        if (input[4] < 26.73) {
            if (input[6] < 54.6) {
                var4 = 1.1739851;
            } else {
                var4 = 2.332292;
            }
        } else {
            if (input[3] < 37.91) {
                var4 = -1.7736355;
            } else {
                var4 = 0.24273592;
            }
        }
    }
    double var5;
    if (input[6] < 48.1) {
        if (input[3] < 36.33) {
            var5 = 0.8130227;
        } else {
            var5 = 2.91616;
        }
    } else {
        if (input[4] < 28.72) {
            if (input[4] < 26.73) {
                var5 = 1.6279191;
            } else {
                var5 = -1.3766658;
            }
        } else {
            if (input[0] < 3.0) {
                var5 = 2.1050735;
            } else {
                var5 = -1.0692261;
            }
        }
    }
    double var6;
    if (input[6] < 49.2) {
        if (input[0] < 1.0) {
            var6 = -1.8384179;
        } else {
            if (input[1] < 166.0) {
                var6 = 2.6129143;
            } else {
                var6 = 0.7034123;
            }
        }
    } else {
        if (input[5] < 88.0) {
            if (input[6] < 54.0) {
                var6 = -1.5449626;
            } else {
                var6 = 0.06316758;
            }
        } else {
            if (input[1] < 100.0) {
                var6 = 2.31955;
            } else {
                var6 = -0.35719472;
            }
        }
    }
    double var7;
    if (input[6] < 50.0) {
        if (input[3] < 36.55) {
            if (input[0] < 1.0) {
                var7 = -1.7005366;
            } else {
                var7 = -0.39829448;
            }
        } else {
            if (input[1] < 166.0) {
                var7 = 2.2563908;
            } else {
                var7 = 0.65065616;
            }
        }
    } else {
        if (input[6] < 54.3) {
            if (input[4] < 27.94) {
                var7 = -0.56051743;
            } else {
                var7 = -2.907672;
            }
        } else {
            if (input[0] < 1.0) {
                var7 = -2.0648813;
            } else {
                var7 = 0.44328842;
            }
        }
    }
    double var8;
    if (input[6] < 50.0) {
        if (input[3] < 36.55) {
            if (input[1] < 83.0) {
                var8 = -1.2942792;
            } else {
                var8 = 0.58595014;
            }
        } else {
            if (input[3] < 37.67) {
                var8 = 1.3466129;
            } else {
                var8 = 2.3023915;
            }
        }
    } else {
        if (input[5] < 88.0) {
            if (input[6] < 54.3) {
                var8 = -1.4426757;
            } else {
                var8 = 0.1369873;
            }
        } else {
            if (input[1] < 100.0) {
                var8 = 2.0133915;
            } else {
                var8 = -0.36365205;
            }
        }
    }
    double var9;
    if (input[6] < 50.0) {
        if (input[3] < 36.55) {
            if (input[1] < 83.0) {
                var9 = -1.1648511;
            } else {
                var9 = 0.54200363;
            }
        } else {
            if (input[3] < 37.67) {
                var9 = 1.133633;
            } else {
                var9 = 1.9537367;
            }
        }
    } else {
        if (input[4] < 27.84) {
            if (input[5] < 86.0) {
                var9 = -0.30407524;
            } else {
                var9 = 1.5403649;
            }
        } else {
            if (input[6] < 53.5) {
                var9 = -2.5488486;
            } else {
                var9 = -0.05394476;
            }
        }
    }
    double var10;
    if (input[0] < 2.0) {
        if (input[0] < 1.0) {
            if (input[2] < 100.0) {
                var10 = -1.9972497;
            } else {
                var10 = -0.48650667;
            }
        } else {
            if (input[1] < 75.0) {
                var10 = -0.052663997;
            } else {
                var10 = 1.4342991;
            }
        }
    } else {
        if (input[0] < 3.0) {
            if (input[4] < 28.42) {
                var10 = -2.5140953;
            } else {
                var10 = 0.74788;
            }
        } else {
            if (input[5] < 84.1) {
                var10 = -0.23521952;
            } else {
                var10 = 1.8131124;
            }
        }
    }
    double var11;
    if (input[4] < 28.93) {
        if (input[4] < 27.84) {
            if (input[4] < 27.61) {
                var11 = -0.16978441;
            } else {
                var11 = 1.4915867;
            }
        } else {
            if (input[0] < 2.0) {
                var11 = -0.13589294;
            } else {
                var11 = -1.7489096;
            }
        }
    } else {
        if (input[1] < 107.0) {
            var11 = 1.5210642;
        } else {
            var11 = -0.3380808;
        }
    }
    double var12;
    if (input[1] < 71.0) {
        if (input[1] < 62.0) {
            if (input[4] < 28.14) {
                var12 = -0.79932135;
            } else {
                var12 = 1.0006729;
            }
        } else {
            if (input[3] < 35.45) {
                var12 = -0.5116696;
            } else {
                var12 = -2.644062;
            }
        }
    } else {
        if (input[3] < 37.91) {
            if (input[5] < 84.8) {
                var12 = -0.49814186;
            } else {
                var12 = 0.76632506;
            }
        } else {
            if (input[4] < 27.47) {
                var12 = -0.13206397;
            } else {
                var12 = 1.9963495;
            }
        }
    }
    double var13;
    if (input[3] < 37.91) {
        if (input[3] < 37.61) {
            if (input[0] < 2.0) {
                var13 = 0.6915963;
            } else {
                var13 = -0.47696987;
            }
        } else {
            if (input[6] < 50.8) {
                var13 = 0.06694642;
            } else {
                var13 = -2.1293478;
            }
        }
    } else {
        if (input[4] < 27.47) {
            if (input[3] < 38.59) {
                var13 = -0.98529476;
            } else {
                var13 = 0.83267987;
            }
        } else {
            if (input[5] < 78.5) {
                var13 = 0.60947937;
            } else {
                var13 = 2.0758736;
            }
        }
    }
    double var14;
    if (input[0] < 1.0) {
        if (input[1] < 75.0) {
            var14 = -0.8483563;
        } else {
            var14 = -1.929078;
        }
    } else {
        if (input[0] < 2.0) {
            if (input[1] < 75.0) {
                var14 = -0.15836221;
            } else {
                var14 = 0.8234323;
            }
        } else {
            if (input[0] < 3.0) {
                var14 = -1.73787;
            } else {
                var14 = 0.49841902;
            }
        }
    }
    double var15;
    if (input[4] < 28.42) {
        if (input[4] < 27.84) {
            if (input[4] < 27.47) {
                var15 = -0.6256418;
            } else {
                var15 = 0.7596746;
            }
        } else {
            if (input[0] < 2.0) {
                var15 = 0.10525017;
            } else {
                var15 = -1.5970583;
            }
        }
    } else {
        if (input[5] < 85.9) {
            if (input[1] < 100.0) {
                var15 = 1.2656257;
            } else {
                var15 = -0.006889801;
            }
        } else {
            if (input[1] < 71.0) {
                var15 = -1.036429;
            } else {
                var15 = 0.36425745;
            }
        }
    }
    double var16;
    if (input[0] < 1.0) {
        if (input[2] < 100.0) {
            var16 = -1.5686547;
        } else {
            var16 = -0.34124452;
        }
    } else {
        if (input[0] < 2.0) {
            if (input[6] < 51.5) {
                var16 = 0.24185304;
            } else {
                var16 = 1.2253454;
            }
        } else {
            if (input[0] < 3.0) {
                var16 = -1.3708653;
            } else {
                var16 = 0.48895675;
            }
        }
    }
    double var17;
    if (input[1] < 83.0) {
        if (input[3] < 37.91) {
            if (input[5] < 85.0) {
                var17 = -1.3213489;
            } else {
                var17 = 0.26069805;
            }
        } else {
            if (input[1] < 68.0) {
                var17 = -0.10260568;
            } else {
                var17 = 1.4609388;
            }
        }
    } else {
        if (input[0] < 3.0) {
            if (input[0] < 2.0) {
                var17 = 0.6148479;
            } else {
                var17 = -1.2499741;
            }
        } else {
            if (input[1] < 107.0) {
                var17 = 1.481111;
            } else {
                var17 = -0.31312868;
            }
        }
    }
    double var18;
    if (input[0] < 1.0) {
        if (input[1] < 75.0) {
            var18 = -0.48279107;
        } else {
            var18 = -1.7355481;
        }
    } else {
        if (input[6] < 60.5) {
            if (input[0] < 2.0) {
                var18 = 0.39992538;
            } else {
                var18 = -0.29851556;
            }
        } else {
            if (input[0] < 2.0) {
                var18 = -0.05709;
            } else {
                var18 = 2.2993793;
            }
        }
    }
    double var19;
    if (input[1] < 71.0) {
        if (input[3] < 36.63) {
            if (input[5] < 85.0) {
                var19 = -0.43393615;
            } else {
                var19 = 1.0691818;
            }
        } else {
            if (input[3] < 37.67) {
                var19 = -2.2452672;
            } else {
                var19 = -0.3799633;
            }
        }
    } else {
        if (input[4] < 27.24) {
            if (input[4] < 27.05) {
                var19 = 0.16081819;
            } else {
                var19 = -1.5902265;
            }
        } else {
            if (input[4] < 27.84) {
                var19 = 0.8374342;
            } else {
                var19 = -0.009018413;
            }
        }
    }
    double var20;
    if (input[4] < 26.73) {
        if (input[4] < 26.37) {
            if (input[3] < 34.67) {
                var20 = 0.11745129;
            } else {
                var20 = 0.49047175;
            }
        } else {
            var20 = 1.4502174;
        }
    } else {
        if (input[6] < 52.5) {
            if (input[6] < 52.4) {
                var20 = 0.07520166;
            } else {
                var20 = 2.7486017;
            }
        } else {
            if (input[6] < 53.7) {
                var20 = -1.9274315;
            } else {
                var20 = -0.21338934;
            }
        }
    }
    double var21;
    if (input[6] < 52.5) {
        if (input[4] < 27.29) {
            if (input[3] < 35.89) {
                var21 = -1.1863228;
            } else {
                var21 = -0.12838212;
            }
        } else {
            if (input[6] < 50.9) {
                var21 = 0.18448117;
            } else {
                var21 = 2.2992632;
            }
        }
    } else {
        if (input[4] < 27.05) {
            if (input[4] < 26.36) {
                var21 = 0.20961228;
            } else {
                var21 = 1.1031252;
            }
        } else {
            if (input[3] < 37.83) {
                var21 = -0.8278115;
            } else {
                var21 = 0.5723832;
            }
        }
    }
    double var22;
    if (input[1] < 71.0) {
        if (input[1] < 62.0) {
            if (input[3] < 36.63) {
                var22 = 0.8243695;
            } else {
                var22 = -0.60662305;
            }
        } else {
            if (input[0] < 1.0) {
                var22 = -0.21710187;
            } else {
                var22 = -1.8500851;
            }
        }
    } else {
        if (input[5] < 81.9) {
            if (input[1] < 83.0) {
                var22 = -0.8773068;
            } else {
                var22 = 0.16020744;
            }
        } else {
            if (input[5] < 85.6) {
                var22 = 1.0811318;
            } else {
                var22 = -0.13704935;
            }
        }
    }
    double var23;
    if (input[4] < 28.93) {
        if (input[0] < 3.0) {
            if (input[5] < 82.2) {
                var23 = -0.018596001;
            } else {
                var23 = -0.8757987;
            }
        } else {
            if (input[3] < 36.77) {
                var23 = 0.80479866;
            } else {
                var23 = -0.47797427;
            }
        }
    } else {
        if (input[3] < 37.55) {
            if (input[0] < 2.0) {
                var23 = 0.31963104;
            } else {
                var23 = -0.071951866;
            }
        } else {
            if (input[4] < 29.45) {
                var23 = 1.0546267;
            } else {
                var23 = 0.1666729;
            }
        }
    }
    double var24;
    if (input[5] < 89.5) {
        if (input[6] < 64.7) {
            if (input[5] < 83.1) {
                var24 = 0.20943673;
            } else {
                var24 = -0.2793044;
            }
        } else {
            var24 = 1.6746249;
        }
    } else {
        var24 = 1.5659497;
    }
    double var25;
    if (input[4] < 27.47) {
        if (input[3] < 36.33) {
            if (input[6] < 52.9) {
                var25 = -1.065039;
            } else {
                var25 = 0.89552075;
            }
        } else {
            if (input[0] < 2.0) {
                var25 = 0.02727852;
            } else {
                var25 = -1.2483089;
            }
        }
    } else {
        if (input[4] < 27.84) {
            if (input[1] < 71.0) {
                var25 = -0.80162364;
            } else {
                var25 = 1.1790353;
            }
        } else {
            if (input[4] < 28.28) {
                var25 = -0.70849717;
            } else {
                var25 = 0.21600209;
            }
        }
    }
    double var26;
    if (input[4] < 27.24) {
        if (input[4] < 27.05) {
            if (input[6] < 53.5) {
                var26 = -0.5894477;
            } else {
                var26 = 0.66715103;
            }
        } else {
            if (input[3] < 37.63) {
                var26 = -1.4105611;
            } else {
                var26 = -0.07024117;
            }
        }
    } else {
        if (input[4] < 27.36) {
            if (input[6] < 50.8) {
                var26 = 0.016631318;
            } else {
                var26 = 1.5762941;
            }
        } else {
            if (input[1] < 71.0) {
                var26 = -0.6378542;
            } else {
                var26 = 0.21446459;
            }
        }
    }
    double var27;
    if (input[0] < 2.0) {
        if (input[0] < 1.0) {
            if (input[1] < 75.0) {
                var27 = -0.14635192;
            } else {
                var27 = -1.1888429;
            }
        } else {
            if (input[1] < 100.0) {
                var27 = 0.56953037;
            } else {
                var27 = -0.28634197;
            }
        }
    } else {
        if (input[6] < 60.5) {
            if (input[6] < 51.7) {
                var27 = 0.27092582;
            } else {
                var27 = -0.6637666;
            }
        } else {
            var27 = 1.6465064;
        }
    }
    double var28;
    if (input[6] < 55.5) {
        if (input[0] < 2.0) {
            if (input[3] < 36.57) {
                var28 = -0.6120983;
            } else {
                var28 = 0.5026599;
            }
        } else {
            if (input[4] < 29.03) {
                var28 = -0.6102496;
            } else {
                var28 = 0.5842525;
            }
        }
    } else {
        if (input[0] < 3.0) {
            if (input[6] < 57.3) {
                var28 = 0.2678036;
            } else {
                var28 = -0.61294985;
            }
        } else {
            if (input[4] < 27.45) {
                var28 = 0.14529064;
            } else {
                var28 = 1.927506;
            }
        }
    }
    double var29;
    if (input[1] < 71.0) {
        if (input[3] < 36.63) {
            if (input[1] < 55.0) {
                var29 = 0.60107374;
            } else {
                var29 = -0.058468096;
            }
        } else {
            if (input[5] < 83.3) {
                var29 = -0.5126625;
            } else {
                var29 = -1.6311554;
            }
        }
    } else {
        if (input[0] < 3.0) {
            if (input[0] < 2.0) {
                var29 = 0.11760202;
            } else {
                var29 = -0.81437004;
            }
        } else {
            if (input[5] < 81.9) {
                var29 = -0.21275811;
            } else {
                var29 = 0.95741975;
            }
        }
    }
    double var30;
    if (input[6] < 58.9) {
        if (input[5] < 89.5) {
            if (input[3] < 35.15) {
                var30 = 0.6811905;
            } else {
                var30 = -0.112916276;
            }
        } else {
            var30 = 1.1691071;
        }
    } else {
        if (input[0] < 3.0) {
            if (input[1] < 88.0) {
                var30 = 0.036261063;
            } else {
                var30 = -0.6999842;
            }
        } else {
            if (input[4] < 27.45) {
                var30 = 0.49900323;
            } else {
                var30 = 1.4472494;
            }
        }
    }
    double var31;
    if (input[3] < 37.29) {
        if (input[6] < 56.9) {
            if (input[3] < 37.21) {
                var31 = -0.08843801;
            } else {
                var31 = 1.442323;
            }
        } else {
            if (input[0] < 2.0) {
                var31 = 0.03297329;
            } else {
                var31 = 1.65212;
            }
        }
    } else {
        if (input[6] < 50.1) {
            if (input[6] < 46.3) {
                var31 = 0.012388142;
            } else {
                var31 = 0.4864326;
            }
        } else {
            if (input[3] < 37.91) {
                var31 = -0.95718575;
            } else {
                var31 = -0.2571344;
            }
        }
    }
    double var32;
    if (input[3] < 37.29) {
        if (input[6] < 56.9) {
            if (input[3] < 37.21) {
                var32 = 0.0038164672;
            } else {
                var32 = 1.2980908;
            }
        } else {
            if (input[0] < 2.0) {
                var32 = 0.090362936;
            } else {
                var32 = 1.4538655;
            }
        }
    } else {
        if (input[4] < 28.67) {
            if (input[0] < 2.0) {
                var32 = 0.019340515;
            } else {
                var32 = -0.73018336;
            }
        } else {
            if (input[4] < 29.04) {
                var32 = 0.66344976;
            } else {
                var32 = 0.12175294;
            }
        }
    }
    double var33;
    if (input[0] < 1.0) {
        if (input[2] < 100.0) {
            if (input[1] < 71.0) {
                var33 = -0.06267586;
            } else {
                var33 = -0.7488913;
            }
        } else {
            var33 = 0.10401536;
        }
    } else {
        if (input[3] < 35.15) {
            if (input[3] < 34.67) {
                var33 = -0.070322804;
            } else {
                var33 = 1.3045177;
            }
        } else {
            if (input[0] < 2.0) {
                var33 = 0.23097463;
            } else {
                var33 = -0.17478879;
            }
        }
    }
    double var34;
    if (input[3] < 37.29) {
        if (input[6] < 56.9) {
            if (input[3] < 37.21) {
                var34 = 0.034229413;
            } else {
                var34 = 1.1451848;
            }
        } else {
            if (input[0] < 2.0) {
                var34 = 0.029858494;
            } else {
                var34 = 1.2559968;
            }
        }
    } else {
        if (input[4] < 27.66) {
            if (input[3] < 38.01) {
                var34 = -1.1973981;
            } else {
                var34 = 0.016305543;
            }
        } else {
            if (input[4] < 27.81) {
                var34 = 0.8932269;
            } else {
                var34 = -0.13337226;
            }
        }
    }
    double var35;
    if (input[3] < 37.29) {
        if (input[6] < 56.9) {
            if (input[6] < 52.6) {
                var35 = 0.36873412;
            } else {
                var35 = -0.19003356;
            }
        } else {
            if (input[0] < 2.0) {
                var35 = 0.026150133;
            } else {
                var35 = 1.1052771;
            }
        }
    } else {
        if (input[3] < 37.91) {
            if (input[4] < 28.26) {
                var35 = -1.1502849;
            } else {
                var35 = -0.10256104;
            }
        } else {
            if (input[6] < 58.9) {
                var35 = -0.078189015;
            } else {
                var35 = 0.9442761;
            }
        }
    }
    double var36;
    if (input[4] < 27.24) {
        if (input[5] < 83.1) {
            if (input[5] < 81.9) {
                var36 = -0.15390372;
            } else {
                var36 = 0.8257568;
            }
        } else {
            if (input[4] < 26.65) {
                var36 = 0.05793419;
            } else {
                var36 = -1.422096;
            }
        }
    } else {
        if (input[5] < 84.2) {
            if (input[5] < 84.0) {
                var36 = 0.03536129;
            } else {
                var36 = -1.3422401;
            }
        } else {
            if (input[4] < 27.81) {
                var36 = 1.4815997;
            } else {
                var36 = 0.05583446;
            }
        }
    }
    double var37;
    if (input[3] < 37.61) {
        if (input[6] < 51.3) {
            if (input[6] < 49.2) {
                var37 = 0.041975096;
            } else {
                var37 = -0.89074135;
            }
        } else {
            if (input[6] < 52.5) {
                var37 = 0.87764233;
            } else {
                var37 = 0.10038653;
            }
        }
    } else {
        if (input[3] < 37.87) {
            if (input[4] < 28.11) {
                var37 = -1.2056699;
            } else {
                var37 = -0.30976582;
            }
        } else {
            if (input[4] < 27.54) {
                var37 = -0.25442028;
            } else {
                var37 = 0.38829082;
            }
        }
    }
    double var38;
    if (input[3] < 37.29) {
        if (input[6] < 55.2) {
            if (input[3] < 36.55) {
                var38 = -0.4045655;
            } else {
                var38 = 0.31651798;
            }
        } else {
            if (input[0] < 3.0) {
                var38 = 0.2016102;
            } else {
                var38 = 0.7817839;
            }
        }
    } else {
        if (input[3] < 37.83) {
            if (input[6] < 49.2) {
                var38 = -0.05259514;
            } else {
                var38 = -0.9047546;
            }
        } else {
            if (input[6] < 58.9) {
                var38 = -0.069187604;
            } else {
                var38 = 0.53843635;
            }
        }
    }
    double var39;
    if (input[5] < 89.5) {
        if (input[4] < 27.64) {
            if (input[3] < 36.45) {
                var39 = 0.13931791;
            } else {
                var39 = -0.41922536;
            }
        } else {
            if (input[4] < 27.84) {
                var39 = 0.71300787;
            } else {
                var39 = -0.03149317;
            }
        }
    } else {
        if (input[0] < 2.0) {
            var39 = 0.94037706;
        } else {
            var39 = 0.23867112;
        }
    }
    return 112.86168224299064 + (var0 + var1 + var2 + var3 + var4 + var5 + var6 + var7 + var8 + var9 + var10 + var11 + var12 + var13 + var14 + var15 + var16 + var17 + var18 + var19 + var20 + var21 + var22 + var23 + var24 + var25 + var26 + var27 + var28 + var29 + var30 + var31 + var32 + var33 + var34 + var35 + var36 + var37 + var38 + var39);
}
