#pragma once

int soc_init();
int get_level_from_id(char **out_data, int id);
#ifdef __PSP__
typedef void (*net_progress_cb)(int downloaded, int total, void *ud);
int net_search_levels(char **out_data, int type, const char *query, int page,
                      const char *diff, const char *len, int star, int featured,
                      int demon_filter);
int net_get_song_info(char **out_data, int song_id);
int net_get_comments(char **out_data, int level_id, int page, int mode);
int net_download_file(const char *url, const char *dest_path);
int net_download_file_cb(const char *url, const char *dest_path, net_progress_cb cb, void *ud);
int net_open_wifi_dialog(void);
#endif
void soc_exit();
