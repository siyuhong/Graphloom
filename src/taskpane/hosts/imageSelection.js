const normalizeCode = (code) => code.replace(/\r\n?/g, "\n");

// Keep the source that the draft was based on until it is explicitly reloaded
// or safely synchronized. A notification must not silently authorize a write
// over an external edit while leaving an older draft in the editor.
export function reconcileSelectedImage(loadedImage, image, draftCode) {
  const sameImage = loadedImage?.id === image.id;
  const sourceChanged = sameImage && loadedImage.code !== image.code;
  const canSynchronize =
    !sameImage ||
    (sourceChanged &&
      (normalizeCode(draftCode) === normalizeCode(loadedImage.code) ||
        normalizeCode(draftCode) === normalizeCode(image.code)));
  const baseline = canSynchronize ? { id: image.id, code: image.code } : loadedImage;

  return {
    loadedImage: baseline,
    activeImage: { id: baseline.id, originalCode: baseline.code },
    codeToLoad: canSynchronize ? normalizeCode(image.code) : undefined,
    conflict: sourceChanged && !canSynchronize ? image : null,
  };
}
