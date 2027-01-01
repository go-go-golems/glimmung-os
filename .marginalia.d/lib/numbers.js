/** Fits the text of a folder whose name begins with this number: 5 or "05" */
export const numbered = (folder, n) => x =>
  x.path.startsWith(`${folder}/${String(n).padStart(2, '0')}-`);
