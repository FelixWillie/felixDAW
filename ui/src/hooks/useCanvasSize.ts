import { RefObject, useEffect, useState } from 'react';

export interface CanvasDimensions {
  width: number;
  height: number;
}

/**
 * Observes a canvas wrapper container via ResizeObserver (plus window resize fallback)
 * so HTML5 canvases immediately redraw sharply on maximize, splitter drag, panel toggle, or DPI change.
 */
export function useCanvasSize(ref: RefObject<HTMLDivElement | null>): CanvasDimensions {
  const [size, setSize] = useState<CanvasDimensions>({ width: 0, height: 0 });

  useEffect(() => {
    const el = ref.current;
    if (!el) return;

    const measure = () => {
      const w = el.clientWidth;
      const h = el.clientHeight;
      setSize((prev) => (prev.width === w && prev.height === h ? prev : { width: w, height: h }));
    };

    measure();

    let ro: ResizeObserver | null = null;
    if (typeof ResizeObserver !== 'undefined') {
      ro = new ResizeObserver(() => measure());
      ro.observe(el);
    }
    window.addEventListener('resize', measure);

    return () => {
      if (ro) ro.disconnect();
      window.removeEventListener('resize', measure);
    };
  }, [ref]);

  return size;
}
