/* global console, document, Image, btoa, URL, Blob, FileReader */

import { readSvgGeometry } from "./utils/diagramUtils";
import { getDiagramInsertLayout } from "./utils/diagramSizing";
import { prepareSvgForExport } from "./utils/svgSanitizer";
import { nativeRequest } from "./hosts/nativeBridge";

// Keep PNG data binary until the final bridge message needs base64.
function canvasToBase64Png(canvas) {
  return new Promise((resolve, reject) => {
    try {
      canvas.toBlob((blob) => {
        if (!blob) {
          reject(new Error("Canvas export produced no image"));
          return;
        }
        const reader = new FileReader();
        reader.onload = () => {
          const result = typeof reader.result === "string" ? reader.result : "";
          const comma = result.indexOf(",");
          resolve(comma >= 0 ? result.slice(comma + 1) : "");
        };
        reader.onerror = () => reject(new Error("Could not read the rendered PNG"));
        reader.readAsDataURL(blob);
      }, "image/png");
    } catch (error) {
      // SecurityError: the SVG still contained HTML content. Let the caller
      // classify it instead of reporting a generic canvas failure.
      reject(error);
    }
  });
}

async function svgToBase64Png(svgContent, layout) {
  return new Promise((resolve, reject) => {
    let objectUrl = null;
    let hasRetriedWithDataUrl = false;

    try {
      const canvas = document.createElement("canvas");
      const ctx = canvas.getContext("2d");

      if (!ctx) {
        reject(new Error("Failed to get canvas context"));
        return;
      }

      const img = new Image();
      img.crossOrigin = "anonymous";

      img.onload = async () => {
        try {
          if (
            objectUrl &&
            typeof URL !== "undefined" &&
            typeof URL.revokeObjectURL === "function"
          ) {
            URL.revokeObjectURL(objectUrl);
            objectUrl = null;
          }

          const { width: displayWidth, height: displayHeight } = layout.displaySize;
          const { width: canvasWidth, height: canvasHeight } = layout.rasterSize;
          const { effectiveDpi } = layout;

          console.log(
            `Creating PNG ${canvasWidth}x${canvasHeight}px (${effectiveDpi} DPI) for`,
            displayWidth,
            "x",
            displayHeight,
            "pt"
          );

          canvas.width = canvasWidth;
          canvas.height = canvasHeight;

          // Enable high-quality rendering
          ctx.imageSmoothingEnabled = true;
          ctx.imageSmoothingQuality = "high";

          // Fill with white background (Word expects non-transparent images)
          ctx.fillStyle = "white";
          ctx.fillRect(0, 0, canvasWidth, canvasHeight);

          // Draw the SVG scaled to fill the canvas exactly
          ctx.drawImage(img, 0, 0, canvasWidth, canvasHeight);

          const pngBase64 = await canvasToBase64Png(canvas);

          console.log("PNG created successfully at", effectiveDpi, "DPI");

          // Return display size in points (Word's unit), not pixel size
          resolve({ base64: pngBase64, width: displayWidth, height: displayHeight });
        } catch (err) {
          reject(err);
        }
      };

      img.onerror = () => {
        if (objectUrl && typeof URL !== "undefined" && typeof URL.revokeObjectURL === "function") {
          URL.revokeObjectURL(objectUrl);
          objectUrl = null;
        }

        if (!hasRetriedWithDataUrl) {
          hasRetriedWithDataUrl = true;
          img.src = svgDataUrl;
          return;
        }

        reject(new Error("Failed to load SVG image"));
      };

      // Decode the SVG at the final pixel dimensions as well as drawing it
      // onto a large canvas, avoiding an intermediate low-resolution image.
      const fixedSvgContent = prepareSvgForExport(svgContent, layout.rasterSize);

      // Create a data URL directly from the SVG to avoid CORS issues
      const svgBase64 = btoa(unescape(encodeURIComponent(fixedSvgContent)));
      const svgDataUrl = `data:image/svg+xml;base64,${svgBase64}`;

      if (typeof Blob !== "undefined" && typeof URL !== "undefined" && URL.createObjectURL) {
        const svgBlob = new Blob([fixedSvgContent], { type: "image/svg+xml;charset=utf-8" });
        objectUrl = URL.createObjectURL(svgBlob);
        img.src = objectUrl;
      } else {
        img.src = svgDataUrl;
      }
    } catch (err) {
      if (objectUrl && typeof URL !== "undefined" && typeof URL.revokeObjectURL === "function") {
        URL.revokeObjectURL(objectUrl);
      }
      reject(err);
    }
  });
}

export async function getSelectedMermaidImage() {
  return nativeRequest("getSelectedImage");
}

export async function insertDiagram(svgContent, mermaidCode, options = {}) {
  const format = options.format ?? "png";
  if (!["png", "svg"].includes(format)) {
    throw new Error("Unsupported image format. Choose PNG or SVG.");
  }
  if (typeof svgContent !== "string" || !svgContent.includes("<svg")) {
    throw new Error("Invalid SVG content provided");
  }
  const geometry = readSvgGeometry(svgContent);
  // Bind the document and object before preparing either image format.
  const target = await nativeRequest("captureTarget", {
    expected: options.expectedImage ?? null,
  });
  try {
    const page = await nativeRequest("getPageDimensions", { target });
    const layout = getDiagramInsertLayout(geometry, page, options);
    // Keep the shared preview's vector geometry and Unicode labels intact.
    // SVG never passes through a canvas or depends on raster pixel limits.
    const image =
      format === "svg"
        ? { svg: prepareSvgForExport(svgContent, geometry) }
        : { pngBase64: (await svgToBase64Png(svgContent, layout)).base64 };
    return await nativeRequest("insertImage", {
      target,
      code: mermaidCode,
      format,
      ...image,
      width: layout.displaySize.width,
      height: layout.displaySize.height,
    });
  } finally {
    // Release is idempotent, including after an uncertain write timeout.
    nativeRequest("releaseTarget", { target }).catch(() => {});
  }
}
