/*
 * state_file.c
 *
 *  Created on: Jan 1, 2024
 *      Author: g0kla
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>
 *
 *
 *  Load user state variables from a file.
 *
 */

#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include "config.h"
#include "state_file.h"
#include "str_util.h"
#include "pacsat_broadcast.h"
#include "ftl0.h"
#include "iors_log.h"

/* Forward functions */
int save_int_key_value(char * key, int val, FILE *file);

static char filename[MAX_FILE_PATH_LEN];

/* These global variables are in the state file and are resaved when changed.  These default values are
 * overwritten when the state file is loaded */
int g_state_pb_open = PB_STATE_COMMAND;
int g_state_uplink_open = FTL0_STATE_SHUT;
int g_pb_status_period_in_seconds = 30;
int g_pb_max_period_for_client_in_seconds = 600; // This is 10 mins in the spec 10*60 seconds
int g_uplink_status_period_in_seconds = 30;
int g_uplink_max_period_for_client_in_seconds = 600; // This is 10 mins in the spec 10*60 seconds
int g_dir_max_file_age_in_seconds = 4320000; // 50 Days or 50 * 24 * 60 * 60 seconds
int g_dir_maintenance_period_in_seconds = 1; // check one node after this delay
int g_ftl0_maintenance_period_in_seconds = 60; // check after this delay
int g_file_queue_check_period_in_seconds = 5; // check after this delay
int g_state_pacsat_log_level = INFO_LOG;
int g_state_image_signing_key_number = 0;

int g_dir_next_file_number = 0; // this is updated from the state file and then when the dir is loaded
int g_ftl0_max_file_size = 153600; // 150k max file size
int g_ftl0_max_upload_age_in_seconds = 5 * 24 * 60 * 60; // 5 days
int g_telem_send_period_in_seconds = DEFAULT_PERIOD_TO_SEND_TELEM; // 2 mins


void load_state(char *filepath) {
	strlcpy(filename, filepath, sizeof(filename));
	char *key;
	char *value;
	char *search = "=";
	debug_print("Loading state from: %s:\n", filename);
	FILE *file = fopen ( filename, "r" );
	if ( file != NULL ) {
		char line [ MAX_CONFIG_LINE_LENGTH ]; /* or other suitable maximum line size */
		while ( fgets ( line, sizeof line, file ) != NULL ) /* read a line */ {

			/* Token will point to the part before the =
			 * Using strtok safe here because we do not have multiple delimiters and
			 * no other threads started at this time. */
			key = strtok(line, search);

			// Token will point to the part after the =.
			value = strtok(NULL, search);
			if (value != NULL) { /* Ignore line with no key value pair */;
			debug_print(" %s",key);
			value[strcspn(value,"\n")] = 0; // Move the nul termination to get rid of the new line
			debug_print(" = %s\n",value);
			if (strcmp(key, STATE_PB_OPEN) == 0) {
				g_state_pb_open = atoi(value);
			} else if (strcmp(key, STATE_UPLINK_OPEN) == 0) {
				g_state_uplink_open = atoi(value);
			} else if (strcmp(key, PB_STATUS_PERIOD_IN_SECONDS) == 0) {
				g_pb_status_period_in_seconds = atoi(value);
			} else if (strcmp(key, PB_MAX_PERIOD_FOR_CLIENT_IN_SECONDS) == 0) {
				g_pb_max_period_for_client_in_seconds = atoi(value);
			} else if (strcmp(key, UPLINK_STATUS_PERIOD_IN_SECONDS) == 0) {
				g_uplink_status_period_in_seconds = atoi(value);
			} else if (strcmp(key, UPLINK_MAX_PERIOD_FOR_CLIENT_IN_SECONDS) == 0) {
				g_uplink_max_period_for_client_in_seconds = atoi(value);
			} else if (strcmp(key, DIR_MAX_FILE_AGE_IN_SECONDS) == 0) {
				g_dir_max_file_age_in_seconds = atoi(value);
			} else if (strcmp(key, DIR_MAINTENANCE_IN_SECONDS) == 0) {
				g_dir_maintenance_period_in_seconds = atoi(value);
			} else if (strcmp(key, FTL0_MAINTENANCE_IN_SECONDS) == 0) {
				g_ftl0_maintenance_period_in_seconds = atoi(value);
			} else if (strcmp(key, FILE_QUEUE_CHECK_IN_SECONDS) == 0) {
				g_file_queue_check_period_in_seconds = atoi(value);
			} else if (strcmp(key, DIR_NEXT_FILE_NUMBER) == 0) {
				g_dir_next_file_number = atoi(value);
			} else if (strcmp(key, FTL0_MAX_FILE_SIZE) == 0) {
				g_ftl0_max_file_size = atoi(value);
			} else if (strcmp(key, FTL0_MAX_UPLOAD_AGE_IN_IN_SECONDS) == 0) {
				g_ftl0_max_upload_age_in_seconds = atoi(value);
			} else if (strcmp(key, STATE_PACSAT_LOG_LEVEL) == 0) {
				g_state_pacsat_log_level = atoi(value);
			} else if (strcmp(key, TELEM_SEND_PERIOD_IN_SECONDS) == 0) {
				g_telem_send_period_in_seconds = atoi(value);
			} else if (strcmp(key, STATE_IMAGE_SIGNING_KEY_NUMBER) == 0) {
				g_state_image_signing_key_number = atoi(value);
			} else {
				error_print("Unknown key in state file: %s : %s\n",filename, key);
			}
			}
		}
		fclose ( file );
	} else {
		debug_print("Could not load state file: %s\n", filename);
	}
}

void save_state(void) {
	if (filename[0] == '\0') {
		/* State was never loaded by this process (e.g. pacsat_preload),
		 * so there is nothing to save and no file we own */
		return;
	}
	char tmp_filename[MAX_FILE_PATH_LEN];
	strlcpy(tmp_filename, filename, sizeof(tmp_filename));
	strlcat(tmp_filename, ".tmp", sizeof(tmp_filename));

	//debug_print("Saving state to: %s:\n", tmp_filename);
	FILE *file = fopen ( tmp_filename, "w" );
	if ( file == NULL ) {
		return; /* Old state file is untouched */
	}
	if(save_int_key_value(STATE_PB_OPEN, g_state_pb_open, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(STATE_UPLINK_OPEN, g_state_uplink_open, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(PB_STATUS_PERIOD_IN_SECONDS, g_pb_status_period_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(PB_MAX_PERIOD_FOR_CLIENT_IN_SECONDS, g_pb_max_period_for_client_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(UPLINK_STATUS_PERIOD_IN_SECONDS, g_uplink_status_period_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(UPLINK_MAX_PERIOD_FOR_CLIENT_IN_SECONDS, g_uplink_max_period_for_client_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(DIR_MAX_FILE_AGE_IN_SECONDS, g_dir_max_file_age_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(DIR_MAINTENANCE_IN_SECONDS, g_dir_maintenance_period_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(FTL0_MAINTENANCE_IN_SECONDS, g_ftl0_maintenance_period_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(FILE_QUEUE_CHECK_IN_SECONDS, g_file_queue_check_period_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(DIR_NEXT_FILE_NUMBER, g_dir_next_file_number, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(FTL0_MAX_FILE_SIZE, g_ftl0_max_file_size, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(FTL0_MAX_UPLOAD_AGE_IN_IN_SECONDS, g_ftl0_max_upload_age_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(STATE_PACSAT_LOG_LEVEL, g_state_pacsat_log_level, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(TELEM_SEND_PERIOD_IN_SECONDS, g_telem_send_period_in_seconds, file) == EXIT_FAILURE) { fclose(file); return;}
	if(save_int_key_value(STATE_IMAGE_SIGNING_KEY_NUMBER, g_state_image_signing_key_number, file) == EXIT_FAILURE) { fclose(file); return;}

	/* fflush moves the stdio buffer to the kernel, fsync moves it to the disk */
	if (fflush(file) != 0 || fsync(fileno(file)) != 0) {
		debug_print("ERROR: fsync failed for %s (%s)\n", tmp_filename, strerror(errno));
		fclose(file);
		unlink(tmp_filename); // Remove incomplete file
		return;
	}
	/* fclose flushes buffered data; it can fail e.g. on a full disk.
	 * If it does, keep the old state file. */
	if (fclose(file) != 0) {
		error_print("ERROR: Closing pacsat state file\n");
		remove(tmp_filename);
		return;
	}
	/* This rename is atomic and overwrites the existing file.  So we either
	 * get the whole new file or we stay with the old one. */
	rename(tmp_filename, filename);
	// Make the rename durable.  Sync the folder that holds the state file.
	char folder_path[MAX_FILE_PATH_LEN];
	strlcpy(folder_path, filename, sizeof(folder_path));
	char *slash = strrchr(folder_path, '/');
	if (slash == NULL) {
		strlcpy(folder_path, ".", sizeof(folder_path)); // No path, so current dir
	} else if (slash == folder_path) {
		folder_path[1] = 0; // File is in the root dir, keep the "/"
	} else {
		*slash = 0;
	}
	int dir_fd = open(folder_path, O_RDONLY);
	if (dir_fd >= 0) {
		fsync(dir_fd);
		close(dir_fd);
	}
}

int save_int_key_value(char * key, int val, FILE *file) {
	char buf[MAX_CONFIG_LINE_LENGTH];
	strlcpy(buf, key, sizeof(buf));
	strlcat(buf, "=", sizeof(buf));
	char int_str[25];
	snprintf(int_str, 25, "%d\n",val);
	strlcat(buf, int_str, sizeof(buf));
	int rc = fputs(buf, file);
	if (rc == EOF) return EXIT_FAILURE;
	return EXIT_SUCCESS;
}
