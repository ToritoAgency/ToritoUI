<script lang="ts">
  export let axis: 'x' | 'y';
  export let value: number;
  export let min: number;
  export let max: number;
  /** True when the sized panel comes after the handle. */
  export let invert = false;

  /** Follow the pointer until it is released. */
  function drag(event: PointerEvent) {
    event.preventDefault();
    const start = axis === 'x' ? event.clientX : event.clientY;
    const initial = value;
    const move = (e: PointerEvent) => {
      const delta = (axis === 'x' ? e.clientX : e.clientY) - start;
      value = Math.max(min, Math.min(max, initial + (invert ? -delta : delta)));
    };
    const end = () => {
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', end);
    };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', end);
  }
</script>

<div class="split {axis}" role="separator" on:pointerdown={drag}></div>

<style>
  .split {
    flex: none;
    touch-action: none;
  }
  .x {
    width: 5px;
    cursor: col-resize;
  }
  .y {
    height: 5px;
    cursor: row-resize;
  }
  .split:hover {
    background: var(--muted);
  }
</style>
