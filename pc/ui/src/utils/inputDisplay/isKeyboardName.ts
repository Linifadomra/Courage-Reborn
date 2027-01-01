const otherNames = /^(---|\?\?\?|Btn \d+|Axis[+-]|[a-z].*)?$/;

export function isKeyboardName(name: string): boolean {
  return !otherNames.test(name);
}
