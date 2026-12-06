/* pid.c */
#include "pid.h"

static float clampf(float v, float lo, float hi)
{
  return (v < lo) ? lo : (v > hi) ? hi : v;
}

void pid_init(pid_ctrl_t *p, float kp, float ki, float kd, float i_limit, float out_limit)
{
  p->kp = kp;  p->ki = ki;  p->kd = kd;
  p->i_limit = i_limit;
  p->out_limit = out_limit;
  pid_reset(p);
}

void pid_reset(pid_ctrl_t *p)
{
  p->i_term = 0.0f;
  p->prev_err = 0.0f;
  p->has_prev = 0;
}

float pid_update(pid_ctrl_t *p, float err)
{
  /* P: hatayla orantili */
  float p_out = p->kp * err;

  /* I: hatayi biriktir, ama sinirla (anti-windup) */
  p->i_term = clampf(p->i_term + p->ki * err, -p->i_limit, p->i_limit);

  /* D: hatanin degisim hizi; ilk adimda 0 */
  float d_out = p->has_prev ? p->kd * (err - p->prev_err) : 0.0f;
  p->prev_err = err;
  p->has_prev = 1;

  return clampf(p_out + p->i_term + d_out, -p->out_limit, p->out_limit);
}
