idf_component_register(SRCS "main.c" "control.c" "settings.c" "sensors.c"
                            "crossing.c" "passage.c" "train_tracker.c" "mode_one_way.c"
                            "mode_single_track.c" "mode_two_tracks.c"
                            "link.c" "radio.c" "gate.c" "lights.c" "servo.c" "audio.c" "web.c"
                    INCLUDE_DIRS "."
                    EMBED_FILES "sound.wav" "index.html")
