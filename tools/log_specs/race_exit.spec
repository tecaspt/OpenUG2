expect 2 /FE_TRACE .* open screen=MAIN/
expect 2 /FE_TRACE .* build screen=MAIN/
expect 1 /FE_TRACE .* return begin/
expect 1 /FE_TRACE .* return assets-ready/
expect 1 /FE_TRACE .* return presented/
expect 1 /FE_TRACE .* music return-ready/
# Boot, race launch, pause, return: an extra resume or later restart must fail.
expect 4 /FE_TRACE .* music start /
capture RETURN_FRAME /FE_TRACE f=([0-9]+) return begin/
capture MAIN_FRAME /FE_TRACE f=([0-9]+) return assets-ready/
order /return begin/ /FE_TRACE f={RETURN_FRAME} open screen=LOADING/ /return assets-ready/ /FE_TRACE f={MAIN_FRAME} open screen=MAIN/ /FE_TRACE f={MAIN_FRAME} package=UI_Main.fng/ /return prepared/ /return presented/ /FE_TRACE f={MAIN_FRAME} music start .*context=0/ /music return-ready/
forbid /FE_TRACE f={RETURN_FRAME} music start/
expect 1 /FE_TRACE f={MAIN_FRAME} music start .*context=0/
expect /SCRIPT .*screen=MAIN rs=1 ract=0/
forbid /return preparation failed/
forbid /[Ss]egmentation fault/
