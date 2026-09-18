function element_0(shader, t_base, t_second, t_detail)
    shader:begin("stub_screen_space", "benders_map_debug")
        :fog(false)
        :zb(false, false)
    shader:dx10texture("s_benders", "$user$benders")
    shader:dx10texture("s_benders_aux", "$user$benders_aux")
end

function element_1(shader, t_base, t_second, t_detail)
    shader:begin("stub_screen_space", "benders_map_debug")
        :fog(false)
        :zb(false, false)
    shader:dx10texture("s_benders", "$user$benders_old")
    shader:dx10texture("s_benders_aux", "$user$benders_aux_old")
end
