import {roundDownNearest, roundUpNearest} from './math_utils';

describe('roundUpNearest()', () => {
  it('rounds decimal values up to the right step size', () => {
    expect(roundUpNearest(0.1, 0.5)).toBeCloseTo(0.5);
    expect(roundUpNearest(17.2, 0.5)).toBeCloseTo(17.5);
  });
});

describe('roundDownNearest()', () => {
  it('rounds decimal values down to the right step size', () => {
    expect(roundDownNearest(0.4, 0.5)).toBeCloseTo(0.0);
    expect(roundDownNearest(17.4, 0.5)).toBeCloseTo(17.0);
  });
});
