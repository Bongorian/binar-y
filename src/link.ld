ENTRY(_start)
SECTIONS {
    . = 0x42000000;
    .entry : { KEEP(*(.entry)) . = ALIGN(8); }
    /* RM Rev 2, sections 2 and 19.2. Preserve low vectors and top 16 KiB.
       The zImage stays contiguous in SDRAM, including linker veneers. */
    fast_load = LOADADDR(.entry) + SIZEOF(.entry);
    .fast 0x8000 : AT(fast_load) {
        fast_start = .;
        *(.text.poll_stage* .text.scan .text.pad_mask* .text.keys .text.sd_matrix_scan
          .text.stage_input .text.idle5 .text.sd_ready .text.mix_level .text.filter_point*
          .text.cutoff* .text.patch_at* .text.blend* .text.slide_voice .text.voice_reset
          .text.row_cuts* .text.round_wave* .text.triangle .text.midi_span .text.onset*
          .text.pixel_color* .text.night_text .text.width* .text.number
          .text.apply_scene* .text.song_next .text.next_row)
        *(.text.add_voice* .text.mix_span* .text.render .text.point* .text.filtered*
          .text.raw_span* .text.dry_span* .text.synth .text.process_bus* .text.master*
          .text.dma_service* .text.service .text.perf_tick* .text.box .text.print
          .text.live_* .text.ui_draw .text.memcpy .text.memset .text.fire_due*
          .text.begin_bar* .text.step_end* .text.instrument_audio*)
        . = ALIGN(8);
        fast_end = .;
    }
    /* Separate 8 KiB descending stack for a single synchronous render.
       It is scratch space, never copied from the boot image. */
    audio_stack_top = 0x1c000;
    audio_stack_bottom = audio_stack_top - 0x2000;
    ASSERT(fast_end <= audio_stack_bottom, "OCRAM code overlaps audio stack")
    text_base = fast_load + SIZEOF(.fast);
    .text text_base : AT(text_base) { *(.text*) *(.rodata*) }
    .data : { *(.data*) . = ALIGN(4); }
    . = ALIGN(4);
    image_end = .;
    .bss (NOLOAD) : {
        . = ALIGN(16);
        bss_start = .;
        *(.bss*) *(COMMON)
        . = ALIGN(16);
        bss_end = .;
        . += 0x4000;
        stack_top = .;
    }
    ASSERT(stack_top <= 0x42240000, "RAM budget exceeded")
    /* Source copies are filled on demand. Keep the USB trial buffer separate. */
    .samples 0x42240000 (NOLOAD) : { *(.samples) }
    ASSERT(. <= 0x42400000, "sample source overlaps USB staging")
    /DISCARD/ : { *(.comment*) *(.ARM.exidx*) *(.ARM.extab*) }
}
