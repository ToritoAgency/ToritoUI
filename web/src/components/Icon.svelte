<script lang="ts">
  export let name: 'play' | 'pause' | 'step' | 'step-api' | 'caller' | 'restart' | 'stop';

  const shapes = {
    play: '<path class="solid" d="M5 3.5v9l7-4.5z"/>',
    pause: '<path class="solid" d="M4.5 3.5h2.5v9H4.5zM9 3.5h2.5v9H9z"/>',
    step: '<path d="M8 2v7.5M5 6.5l3 3 3-3"/><circle class="solid" cx="8" cy="13" r="1.5"/>',
    'step-api': '<path d="M2 8h8M7 5l3 3-3 3M13 3v10"/>',
    caller: '<path d="M6 3.5 3 6.5l3 3M3 6.5h6.5a3 3 0 0 1 3 3V13"/>',
    restart: '<path d="M12.6 6a5 5 0 1 0 .4 2M13 2.5V6H9.5"/>',
    stop: '<rect class="solid" x="4" y="4" width="8" height="8" rx="1"/>',
  };
</script>

<svg viewBox="0 0 16 16" aria-hidden="true">
  <!-- eslint-disable-next-line svelte/no-at-html-tags -->
  {@html shapes[name]}
</svg>

<style>
  svg {
    width: 16px;
    height: 16px;
    fill: none;
    stroke: currentColor;
    stroke-width: 1.5;
    stroke-linecap: round;
    stroke-linejoin: round;
    vertical-align: middle;
  }
  svg :global(.solid) {
    fill: currentColor;
    stroke: none;
  }
</style>
