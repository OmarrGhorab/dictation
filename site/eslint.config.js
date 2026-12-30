import js from '@eslint/js';
import globals from 'globals';

export default [
  { ignores: ['dist/', 'target/', 'node_modules/', 'vendor/', '.blood/', '.cloudflare/'] },
  js.configs.recommended,
  {
    languageOptions: { globals: { ...globals.browser } },
    rules: {
      eqeqeq: 'error',
      'prefer-const': 'error',
      'no-var': 'error',
      'no-shadow-restricted-names': 'error',
    },
  },
  { files: ['scripts/**', 'tests/**', '*.config.js'], languageOptions: { globals: { ...globals.node } } },
];
