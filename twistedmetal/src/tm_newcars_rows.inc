// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Made by a tool of ours from handling_rows.json, driver/seats.json and dragula_rows.json: change the numbers there, never here.
 * The own numbers of the added cars, in the order of tm_newcars_list.h; newcar_rows() in tm_newcars.cpp, which includes this once, writes them into the program's tables.
 * O = the lender's number stays (it is copied while the game runs: no number of the game stands here). Feet, pounds, miles per hour, seconds. */
namespace newcar_numbers { constexpr float O = __builtin_nanf("");
constexpr TmNewCarRows ROWS[] = {
  { /* 925 Crazy 8, lender 914 */
    /* health, recharge, size of the people */ 160, 32, 0.74f,   /* size when ramming, turbo use, hack time */ 2, 1, 1,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 3400, 138, 1.3f, 0.008f, 2.5f, O, O, 0.023f,
       O, O, O, 0, 140, 1.1f, 0.01f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.705f, 5.127f, -0.527f, 1.281f, -2.825f, -5.127f, -0.405f, 1.424f, 2.705f, 5.127f, -0.527f, 1.281f,
       2.825f, -5.127f, -0.405f, 1.424f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3.2f, 6.3f, 0, 0, -3.2f, -6.3f, 0, 0,
       3.2f, 6.3f, 0, 0, 3.2f, -6.3f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -0.98f, 1.5f, 1.96f, -1.28f, -0.9f, 2.16f, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 926 Yellow Jacket, lender 910 */
    /* health, recharge, size of the people */ 180, 36, 0.76f,   /* size when ramming, turbo use, hack time */ 3, 0.8f, 1.2f,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 4500, 124, 1.3f, 0.0072f, 2.4f, O, O, 0.018f,
       O, O, O, 0, 140, 1.5f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.488f, 4.816f, -0.577f, 1.251f, -2.488f, -4.816f, -0.577f, 1.251f, 2.488f, 4.816f, -0.577f, 1.251f,
       2.488f, -4.816f, -0.577f, 1.251f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3, 6.5f, 0, 0, -3, -6.9f, 0, 0,
       3, 6.5f, 0, 0, 3, -6.9f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -1.05f, 3.24f, 1.87f, -1.35f, 0.84f, 2.07f, 0, 0, 2.4f, 0, -16.5f, 5,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 927 Twister, lender 901 */
    /* health, recharge, size of the people */ 160, 24, 0.57f,   /* size when ramming, turbo use, hack time */ 0, 1.1f, 0.6f,   /* explosion: size, strength, reach */
     { 4, 3, 12, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 1800, 165, 1.3f, 0.0085f, 2.8f, O, O, 0.028f,
       O, O, O, -0.2f, 180, 0.5f, 0, 2.2f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.688f, 4.707f, -0.304f, 1.004f, -3.057f, -4.707f, -0.067f, 1.191f, 2.688f, 4.707f, -0.304f, 1.004f,
       3.057f, -4.707f, -0.067f, 1.191f, 0.6f, 0.6f, 0.6f, 0.6f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -2.9f, 6, 0, 0, -3.3f, -5.6f, 0, 0,
       2.9f, 6, 0, 0, 3.3f, -5.6f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { 0, 2.14f, 0.89f, 0, -0.26f, 1.09f, 0, 0, 1.4f, 0, -15.5f, 3.7f,
       0, 0, 1.4f, 0, -23.5f, 5.4f, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 916 Dragula, lender 910 */
    /* health, recharge, size of the people */ 200, 36, 0.8f,   /* size when ramming, turbo use, hack time */ 3, 1, 1.2f,   /* explosion: size, strength, reach */
     { 5, 4, 14, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 5000, 134, 1.3f, 0.0074f, 2.4f, O, O, 0.019f,
       O, O, O, 0, 140, 1.5f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -3.103f, 7.775f, -1.626f, 1.295f, -3.155f, -7.775f, -1.088f, 1.834f, 3.103f, 7.775f, -1.626f, 1.295f,
       3.155f, -7.775f, -1.088f, 1.834f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3, 9, 0, 0, -3, -9, 0, 0,
       3, 9, 0, 0, 3, -9, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -0.77f, -0.28f, 0.54f, -1.07f, -2.68f, 0.74f, 0, 0, 2.6f, 0, -23, 7,
       0, 0, 2.4f, 0, -33, 9.5f, 0, 2, 1, 0, -72, 22.8f,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 906 Mr. Slam, lender 910 */
    /* health, recharge, size of the people */ 240, 36, 0.919f,   /* size when ramming, turbo use, hack time */ 4, 0.8f, 1.3f,   /* explosion: size, strength, reach */
     { 5, 4, 14, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 6500, 112, 1.4f, 0.0045f, 2, O, O, 0.014f,
       70, O, O, 0, 140, 1.8f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -4.823f, 6.173f, 0.371f, 3.216f, -4.823f, -6.173f, 0.371f, 3.216f, 4.823f, 6.173f, 0.371f, 3.216f,
       4.823f, -6.173f, 0.371f, 3.216f, 0.919f, 0.919f, 0.919f, 0.919f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3.675f, 14.241f, 0, 0, -3.675f, -9.991f, 0, 0,
       3.675f, 14.241f, 0, 0, 3.675f, -9.991f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -0.919f, 1.631f, 7.847f, -1.263f, -1.125f, 8.076f, 0, 0, 7.41f, 0, -27.562f, 16.023f,
       0, 0, 7.41f, 0, -41.344f, 18.32f, 0, 3.445f, 1.668f, 0, -89.578f, 26.704f,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 928 Minion, lender 910 */
    /* health, recharge, size of the people */ 310, 32, 1.123f,   /* size when ramming, turbo use, hack time */ 4, 0.7f, 1.4f,   /* explosion: size, strength, reach */
     { 5, 4, 14, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 7000, 110, 1.3f, 0.0035f, 2, O, O, 0.0119f,
       70, O, O, 0, 140, 1.9f, 0.02f, 1.67f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -6.02f, 11.129f, 1.601f, 4.587f, -6.02f, -11.129f, 1.601f, 4.587f, 6.02f, 11.129f, 1.601f, 4.587f,
       6.02f, -11.129f, 1.601f, 4.587f, 0.719f, 0.719f, 0.719f, 0.719f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -4.672f, 20.484f, 0, 0, -4.672f, -17.699f, 0, 0,
       4.672f, 20.484f, 0, 0, 4.672f, -17.699f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -1.941f, 19.766f, 7.461f, -1.941f, 14.195f, 7.82f, 0, 0, 13.9f, 0, -48, 28.5f,
       0, 0, 13.9f, 0, -72, 33.5f, 0, 3, 4, 0, -125, 30,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 929 Dark Tooth, lender 910 */
    /* health, recharge, size of the people */ 290, 32, 1.25f,   /* size when ramming, turbo use, hack time */ 4, 0.7f, 1.4f,   /* explosion: size, strength, reach */
     { 5, 4, 14, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 6800, 108, 1.3f, 0.0037f, 2, O, O, 0.0115f,
       70, O, O, 0, 140, 1.9f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -5.798f, 12.331f, 0.485f, 3.408f, -5.798f, -12.331f, 0.485f, 3.408f, 5.798f, 12.331f, 0.485f, 3.408f,
       5.798f, -12.331f, 0.485f, 3.408f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -5.2f, 20, 0, 0, -5.2f, -16.4f, 0, 0,
       5.2f, 20, 0, 0, 5.2f, -16.4f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { -1.8f, 24, 9.1f, -1.8f, 18.1f, 9.6f, 0, 12, 17, 0, -42, 34,
       0, 12, 15, 0, -64, 38, 0, 3, 4, 0, -125, 30,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 930 Pizza Boy, lender 910 */
    /* health, recharge, size of the people */ 145, 36, 0.74f,   /* size when ramming, turbo use, hack time */ 1, 1.1f, 0.8f,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 2700, 142, 1.3f, 0.0082f, 2.6f, O, O, 0.025f,
       O, O, O, 0, 140, 0.9f, 0.01f, 2 },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -3.109f, 4.75f, -1.696f, 1.232f, -3.093f, -4.75f, -1.696f, 1.232f, 3.109f, 4.75f, -1.696f, 1.232f,
       3.093f, -4.75f, -1.696f, 1.232f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3, 6.93f, 0, 0, -3, -6.25f, 0, 0,
       3, 6.93f, 0, 0, 3, -6.25f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 931 Spectre, lender 910 */
    /* health, recharge, size of the people */ 140, 36, 0.74f,   /* size when ramming, turbo use, hack time */ 1, 1.1f, 0.8f,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 2900, 150, 1.3f, 0.0083f, 2.6f, O, O, 0.025f,
       O, O, O, 0, 140, 0.9f, 0.01f, 2 },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -3.099f, 4.791f, -1.597f, 1.331f, -3.146f, -4.791f, -1.55f, 1.378f, 3.099f, 4.791f, -1.597f, 1.331f,
       3.146f, -4.791f, -1.55f, 1.378f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3.1f, 7.24f, 0, 0, -3.1f, -6.83f, 0, 0,
       3.1f, 7.24f, 0, 0, 3.1f, -6.83f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 932 Thumper, lender 910 */
    /* health, recharge, size of the people */ 185, 32, 0.76f,   /* size when ramming, turbo use, hack time */ 2, 0.9f, 1.1f,   /* explosion: size, strength, reach */
     { 5, 4, 13, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 4000, 126, 1.3f, 0.0075f, 2.4f, O, O, 0.02f,
       O, O, O, 0, 140, 1.3f, 0.015f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -2.944f, 5.412f, -1.823f, 1.105f, -2.905f, -5.412f, -1.823f, 1.105f, 2.944f, 5.412f, -1.823f, 1.105f,
       2.905f, -5.412f, -1.823f, 1.105f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3.2f, 7.87f, 0, 0, -3.2f, -8.6f, 0, 0,
       3.2f, 7.87f, 0, 0, 3.2f, -8.6f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } },
  { /* 933 White Widow, lender 910 */
    /* health, recharge, size of the people */ 230, 34, 0.8f,   /* size when ramming, turbo use, hack time */ 4, 0.8f, 1.3f,   /* explosion: size, strength, reach */
     { 5, 4, 14, 0, 0, 0, 0, 0 },
    /* mass, top speed, turbo x, pull | start, brake, grip, steering | jump, side, roll, height of the picture | springs, weight when ramming, smash, handbrake */
     { 6000, 110, 1.3f, 0.0048f, 2.1f, O, O, 0.015f,
       70, O, O, 0, 140, 1.7f, 0.02f, 1.9f },
    /* wheels: x, y, z, radius (front left, rear left, front right, rear right); length of the springs */
     { -3.897f, 4.609f, -1.857f, 1.071f, -5.997f, -4.609f, -0.259f, 2.664f, 3.897f, 4.609f, -1.857f, 1.071f,
       5.997f, -4.609f, -0.259f, 2.664f, 0.8f, 0.8f, 0.8f, 0.8f, 0, 0, 0, 0,
       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    /* corners the car feels walls with */
     { -3.64f, 3.82f, 0, 0, -5.8f, -7.3f, 0, 0,
       3.64f, 3.82f, 0, 0, 5.8f, -7.3f, 0, 0 },
    /* views: what it looks at | where it stands; the first = the driver's eyes */
     { O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O,
       O, O, O, O, O, O, O, O, O, O, O, O } }
}; }
