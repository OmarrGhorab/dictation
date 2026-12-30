/* Which computer is this? Browsers don't say which chip a Mac has, so both Macs stay on offer. */
export const OS = (() => {
  const ua = (navigator.userAgentData?.platform || navigator.platform || '') + ' ' + navigator.userAgent;
  if (/android|iphone|ipad/i.test(ua) || (/mac/i.test(ua) && navigator.maxTouchPoints > 1)) return '';
  return /win/i.test(ua) ? 'win' : /mac/i.test(ua) ? 'mac' : /linux/i.test(ua) ? 'linux' : '';
})();
