# Actual package builds, not merely state-machine commands. Failed-resource case uses frame -2.
expect 3 /FE_TRACE f=[0-9]+ open screen=MAIN/
expect 3 /FE_TRACE f=[0-9]+ build screen=MAIN/
expect 3 /FE_TRACE f=[0-9]+ main presented/
expect 3 /FE_TRACE f=[0-9]+ music return-ready/
expect 3 /FE_TRACE f=[0-9]+ music start .*context=0 ambient=0/
# Each route must reveal its prepared carousel before starting its single FE song.
capture PAUSE_FRAME /FE_TRACE f=(1[0-9][0-9]) open screen=MAIN/
capture CONTINUE_FRAME /FE_TRACE f=(2[0-9][0-9]) open screen=MAIN/
capture QUIT_FRAME /FE_TRACE f=(3[0-9][0-9]) open screen=MAIN/
order /FE_TRACE f={PAUSE_FRAME} build screen=MAIN/ /FE_TRACE f={PAUSE_FRAME} package=UI_Main.fng/ /FE_TRACE f={PAUSE_FRAME} return prepared/ /FE_TRACE f={PAUSE_FRAME} main carousel pixels=/ /FE_TRACE f={PAUSE_FRAME} main presented/ /FE_TRACE f={PAUSE_FRAME} music start .*context=0/ /FE_TRACE f={PAUSE_FRAME} music return-ready/
order /FE_TRACE f={CONTINUE_FRAME} build screen=MAIN/ /FE_TRACE f={CONTINUE_FRAME} package=UI_Main.fng/ /FE_TRACE f={CONTINUE_FRAME} return prepared/ /FE_TRACE f={CONTINUE_FRAME} main carousel pixels=/ /FE_TRACE f={CONTINUE_FRAME} main presented/ /FE_TRACE f={CONTINUE_FRAME} music start .*context=0/ /FE_TRACE f={CONTINUE_FRAME} music return-ready/
order /FE_TRACE f={QUIT_FRAME} build screen=MAIN/ /FE_TRACE f={QUIT_FRAME} package=UI_Main.fng/ /FE_TRACE f={QUIT_FRAME} return prepared/ /FE_TRACE f={QUIT_FRAME} main carousel pixels=/ /FE_TRACE f={QUIT_FRAME} main presented/ /FE_TRACE f={QUIT_FRAME} music start .*context=0/ /FE_TRACE f={QUIT_FRAME} music return-ready/
expect /race_exit_test: PASS/
forbid /Assertion .* failed/
forbid /FAIL/
