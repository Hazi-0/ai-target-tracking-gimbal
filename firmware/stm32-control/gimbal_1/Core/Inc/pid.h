/* pid.h - basit PID denetleyici (pan ve tilt icin ayri ornek)
 *
 * Kazanclar "her kontrol adimi (20 ms) basina" tanimli; dt kullanilmiyor.
 * Cikti: o adimda servoya eklenecek duzeltme (mikro saniye).
 */
#ifndef PID_H
#define PID_H

typedef struct {
  float kp, ki, kd;
  float i_term;      /* biriken integral */
  float i_limit;     /* integral sinir (anti-windup) */
  float out_limit;   /* bir adimda en fazla bu kadar duzeltme (us) */
  float prev_err;
  int   has_prev;    /* ilk adimda D terimi ziplamasin diye */
} pid_ctrl_t;

void  pid_init(pid_ctrl_t *p, float kp, float ki, float kd, float i_limit, float out_limit);
void  pid_reset(pid_ctrl_t *p);
float pid_update(pid_ctrl_t *p, float err);

#endif

