// Round a number up to the nearest stepsize.
export function roundUpNearest(val: number, stepsize: number): number {
  return stepsize * Math.ceil(val / stepsize);
}

// Round a number down to the nearest stepsize.
export function roundDownNearest(val: number, stepsize: number): number {
  return stepsize * Math.floor(val / stepsize);
}
