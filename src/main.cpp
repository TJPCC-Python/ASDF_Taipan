// -----------------------------------------------------------------------------
// ASDF 2027 'Taipan' language - (c) 2026 Riley Lorenz  & ASDF Robotics
// -----------------------------------------------------------------------------

#include "main.h"

extern "C" {
#include "api.h"
#include "auton.h"
#include "dead_reckoning.h"
#include "driver.h"
#include "hardware.h"
#include "object.h"
#include "tp_main.h"
#include "vm.h"
};

// #include "IPositionable.hpp"
// #include "navigator.hpp"
#include "navigator.hpp"
#include "odom.hpp"
#include <fstream>
#include <functional>

tracking_wheel lat_wheel = tracking_wheel(odom_perp, 25.4f, -46.97f); // TODO: check offsets
tracking_wheel para_wheel = tracking_wheel(odom_para, 25.4f, 15.0f);

straight_odom_2_wheel odom_sys(lat_wheel, para_wheel);

#ifdef USE_TAIPAN
run_script_params* params;
#endif

std::vector<vec2> odom_buffer;

static void flush_odom_to_sd() {
#ifdef SAVE_ODOM_TRACK
        if (pros::usd::is_installed() && !odom_buffer.empty()) {
                FILE* odom_log_file = fopen("/usd/odom.log", "w");

                if (odom_log_file != nullptr) {
                        for (const auto& pt : odom_buffer) {
                                std::string line = std::format("{:.2f}, {:.2f}\n", pt.x, pt.y);
                                fputs(line.c_str(), odom_log_file);
                        }
                        fclose(odom_log_file);
                }

                // odom_buffer.clear();
        }
#endif
}

static void odom_task_wrapper() {
#ifdef SAVE_ODOM_TRACK
        std::fstream file_strm;
#endif
        pros::Controller mainctrl(CONTROLLER_MASTER);
        pros::IMU imui(imu_port);

        do {
                heading.store(imui.get_heading());
                odom_sys.calc_position();

                vec2 pos = odom_sys.get_position();

                curr_x.store(pos.x);
                curr_y.store(pos.y);
                // printf("Position: %f %f\n", pos.x, pos.y);
                // printf("Position: %f %f\n", pos.x, pos.y);
                mainctrl.print(0, 0, "POS: %.2f %.2f", pos.x, pos.y);
                // mainctrl.print(0, 0, "HD: %.2f", heading.load());
#ifdef SAVE_ODOM_TRACK
                odom_buffer.push_back(pos);

                if (mainctrl.get_digital_new_press(pros::E_CONTROLLER_DIGITAL_X)) {
                        flush_odom_to_sd();
                }
#endif

                pros::delay(5);
        } while (1);
}

void initialize() {
#ifdef USE_INI_LOADER
        // Pull ini files
        get_config(); // TODO: Cache values to files
#endif

        // robot
        init_hardware();

#ifdef USE_TAIPAN
        // Taipan
        std::atomic_init(&abort_auton, false);
        std::atomic_init(&vm_cleanup_done, false);

        params = new run_script_params();
        params->func = init_tp();
        params->interrupt = &abort_auton;
        params->vm_cleanup_atomic = &vm_cleanup_done;

#endif
        calibrate_imu();

        lat_wheel.init_tracking_wheel();
        para_wheel.init_tracking_wheel();

        pros::Task odom_tracker_task(odom_task_wrapper, "ODOM TRACKER");
        printf("x: %f y: %f\n", odom_sys.get_position().x, odom_sys.get_position().y);
        // exit(0);

        pros::screen::print(TEXT_MEDIUM, 0, "Initialised");
        pros::delay(300);
        pros::screen::erase();
}

void disabled() {

}

void competition_initialize() {

}

#ifdef USE_TAIPAN
void delay_thrd(void* main_task_handle) {
        pros::task_t main = (pros::task_t)main_task_handle;

        int millis_start = pros::millis();
        while (pros::millis() - millis_start < 5'000 && !abort_auton.load()) {
                pros::delay(25);
        }

        printf("5 second mark.\n");

        millis_start = pros::millis();
        while (pros::millis() - millis_start < 5'000 && !abort_auton.load()) {
                pros::delay(25);
        }

        printf("10 second mark.\n");

        millis_start = pros::millis();
        while (pros::millis() - millis_start < 4'950 && !abort_auton.load()) {
                pros::delay(25);
        } // leave time for cleanup

        printf("15 second mark.\n");
        printf("AUTON TIME PERIOD FINISHED.\n");
        printf("Script aborted.\n");
        pros::c::task_notify(main);
}
#endif

#include "auton.h"

void autonomous() {
        pros::screen::print(pros::E_TEXT_MEDIUM, 0, "AUTON");

        printf("Tasks: %d\n", pros::Task::get_count());

        pros::Task dead_reckoning_task(dead_reckoning_position_tracker, "AUTON DEAD RECKON / POS TRACKER");
#ifdef USE_TAIPAN
        if (params->func != NULL) {
                printf("Running... \n");
                abort_auton.store(false);

                pros::task_t main_task = pros::c::task_get_current();

                params->main_handle = &main_task;

                printf("Delegating to runtime\n");
                pros::Task taipan_runtime_task(run_script, params, "TAIPAN RUNTIME");
                pros::Task taipan_runtime_aborter_task(delay_thrd, (void*)main_task, "TAIPAN RUNTIME ABORTER");
                pros::c::task_notify_take(true, TIMEOUT_MAX);

                abort_auton.store(true);

                while (!vm_cleanup_done.load()) {
                        pros::delay(10); // wait until vm is ready for completion
                }

                if (!atomic_load(&abort_auton))
                        printf("Script finished.\n");
        } else {
                printf("No script found or compilation failed. Please review error logs.\n");
#endif

                "============================================";
                "|           START HERE                     |";
                "============================================";

                "For the following section only, the below stylistic choices apply:";
                /* style comments describe paramaters you should change. These paramaters can be mutated. */
                // style comments are moreso explanatory in nature

                init_claw();
                toggle_claw(); /* Comment if claw needs to start inverted */

                "ip2p, or 'improved point to point', moves to a specific position (x, y) using heading-lock, disregarding the final heading.";
                "You can usually assume the final heading will be roughly along the delta between the current position and the target, however";
                // We need to create a 'params' struct to store paramaters for the commands. 
                // The params commands specifically store data that doesn't usually change between commands, 
                //   and that is specific to the robot not the command.
                // Can be mutated. Where mentioned, this means you can resuse the struct between commands
                //   and just change the required options using the '.' syntax
                struct p2p_params ip2p_params;

                // The within-range struct is used to determine whether the robot is at its destination.
                struct within_range_data lat_range_data;
                initialise_within_range_data(&lat_range_data); // Sets the struct to default values, handles memory management, and/or prevents illegal options being passed
                lat_range_data.range = 10.0f; /* The maximum lateral error in mms allowed */
                lat_range_data.time = 80.0f; /* How many milliseconds the error must be within range for */

                ip2p_params.lat_exit_range_data = &lat_range_data; // Attach the above struct to the first one
                ip2p_params.exit_range = 2.0; /* Not used at the moment; used for more complex chaining of commands */

                ip2p_params.max_lat_speed = 0.7; /* A value from 0.0-1.0 describing the max lateral speed */
                ip2p_params.min_lat_speed = 0.05; /* As above */
                ip2p_params.max_ang_speed = 0.7; /* As above */
                ip2p_params.min_ang_speed = 0.02; /* As above */

                struct pid_data lat_pid; // Create pids. As above, doing this does not initialise the memory, and so whatever was there before will still be there
                struct pid_data ang_pid;

                initialise_pid_data(&lat_pid); // Sets the struct to default values, handles memory management, and/or prevents illegal options being passed
                initialise_pid_data(&ang_pid); // The angular pid; controls angular correction / heading lock, to keep the robot pointing at the right target

                lat_pid.kp = 4.0; /* Proportional gain */
                lat_pid.ki = 0.0; /* Integral factor */
                lat_pid.kd = 1.5; /* Derivative factor */
                lat_pid.anti_windup_range = 10.0f; /* The cutoff point above which the integral factor is disabled. Set to 0 to disable. */

                ang_pid.kp = 1.8; /* As above */
                ang_pid.ki = 0.0; /* As above */
                ang_pid.kd = 0.5; /* As above */
                ang_pid.anti_windup_range = 15.0f; /* As above */

                ip2p_params.lat_pid = &lat_pid; // Link, as above
                ip2p_params.ang_pid = &ang_pid;

                ip2p_params.lat_slew = .5f; /* The maximum allowable rate of change in the velocity; ie. caps the acceleration to smoothly ramp velocity and prevent 'jerking'.
                                                The unit is 'percent of power per second' */
                ip2p_params.ang_slew = .3f; /* Angular slew, as above */

                ip2p_params.dt = 10.0f; /* Delta-time, or the miniumum milliseconds between loop updates; should be fine as-is */

                " auton_turn is for raw turns, on the spot/arcs. Arcs use the locked_side option, see the example below";
                struct turn_params auton_turn_params;

                struct within_range_data turn_range_data;
                initialise_within_range_data(&turn_range_data); // Sets the struct to default values, handles memory management, and/or prevents illegal options being passed. You get it by now.
                turn_range_data.range = 1.5f; /* As above but for turns, unit is degrees. Not accurate nor consistent past 2 decimal places due to the imu's innate inaccuracy and the fact we only have a 2-wheel odom*/
                turn_range_data.time = 100.0f; /* As above */

                auton_turn_params.turn_exit_range_data = &turn_range_data;
                auton_turn_params.exit_range = 2.0; /* As above */
                auton_turn_params.max_speed = 0.8; /* Max angular speed, out of 1.0 */
                auton_turn_params.min_speed = 0.00; /* As above */

                struct pid_data turn_pid;
                initialise_pid_data(&turn_pid);
                turn_pid.kp = 0.05; /* As above */
                turn_pid.ki = 0.0; /* As above */
                turn_pid.kd = 0.0; /* As above */
                turn_pid.anti_windup_range = 20.0f; /* As above */

                auton_turn_params.turn_pid = &turn_pid;

                auton_turn_params.slew = 1.0f; /* As above, unit is again delta_power/second (power/second^2) */
                auton_turn_params.dt = 10.0f; /* As above */

                "There is also a 'move to position + heading' which uses a carrot point, but as it's untested,";
                "  untuned and more complicated, I'd like to avoid using it";

                // Force the motors to brake properly, which makes the robot stop properly
                set_motors_brake();

                // Command-data is set on a per-command level. Can be mutated. 
                struct auton_command_data ip2p_command; // Create the command struct. Only done once
                ip2p_command.timeout_millis = 800.0f; /* Set the command timeout. Should be as low as possible whilst still completing the movement*/
                ip2p_command.reverse = false; /* Should the movement be done in reverse? (ie. with the back of the robot facing 'forwards')*/

                " IMPORTANT: Minutae about the coordinate system"
                        " Due to odom math being all ******** and my desire to avoid breaking something that currently works,"
                        " the odom coordinates work as follows. If it ain't broke, don't fix it."
                        " Positive Y is forward from the driver station, positive X is to the left of the driver station."
                        " Angles should be normal? But I'd double check. The robot screen has some information if needed, incld. in driver mode"
                        " If it's not working, try flipping the signs or angles around until it does";
                // Do the P2P; this drives it forward 300mm
                improved_point_to_point(vec2(0, 120), ip2p_command, ip2p_params); /* paramaters: target point, command struct, paramater struct. 'vec2()' creates a vector of length 2, ie. the x and y coordinate*/

                // TODO: Deploy toggle used to be here. Will need to be changed so I removed it

                // Delay for 400 msecs
                pros::delay(200);

                // The old toggle code, as an example. Positions tuned with trial and error, as I recommend. 
                // In the next commit I'll re-add the function to reset position based on aligning to the field, should make the positions more 'sane'
                ip2p_command.timeout_millis = 1000.0f;
                ip2p_command.reverse = true;
                improved_point_to_point(vec2(0, -120), ip2p_command, ip2p_params);
                ip2p_command.reverse = false;
                reset_odom_pos(vec2(0, 0));
                improved_point_to_point(vec2(0, 150), ip2p_command, ip2p_params);
                ip2p_command.reverse = true;
                improved_point_to_point(vec2(0, -120), ip2p_command, ip2p_params);
                reset_odom_pos(vec2(0, 0));

                ip2p_command.reverse = false;
                improved_point_to_point(vec2(0, 250), ip2p_command, ip2p_params);


                " Old routine; broken, previously worked. Try at your own risk, or start over";
                " Annotated for more examples. Feel free to copy+paste or chop up bits+pieces";


                // // Score preload
                ip2p_command.timeout_millis = 1000.0f;

                struct auton_turn_target turn_target; // For turn commands, you need to supply a turn target instead of a position.
                turn_target.as.heading = 90.0f; /* Use either .as.heading or .as.position, to point along a specified heading or at a target point respectively */
                turn_target.is_position = false; /* Use this to tell them which of the above to use. Since '.as.' shares the memory for the two options, this is mandatory and must match the .as. option used. */
                turn_target.lock_side = LOCKED_NONE; /* Lock one side of the drivetrain, ie instead of the two pods spinning in opposite directions one will spin whilst the other remains stationary. Useful to move in an arc.*/

                struct auton_command_data turn_cmd; // This stuff is similar to above
                turn_cmd.reverse = false;
                turn_cmd.timeout_millis = 1000.0f;

                improved_auton_turn(turn_target, turn_cmd, auton_turn_params); // Run the turn command

                // Manually spin the lift motors. Power is from -127 to +127, makes sure you then delay to let the motors spin and ALWAYS REMEMBER to stop them after
                pros::Task lift_task([]() {
                        temp_c_spin_motor(motor_lift_a, -100);
                        temp_c_spin_motor(motor_lift_b, -100);
                        pros::delay(900);
                        temp_c_brake_motor(motor_lift_a);
                        temp_c_brake_motor(motor_lift_b);
                });

                ip2p_command.timeout_millis = 1000.0f; // Example of mutating timeout
                improved_point_to_point(vec2(-280, 250), ip2p_command, ip2p_params);

                pros::delay(300);
                temp_c_spin_motor(motor_lift_a, 80);
                temp_c_spin_motor(motor_lift_b, 80);
                pros::delay(400);
                temp_c_brake_motor(motor_lift_a);
                temp_c_brake_motor(motor_lift_b);

                reset_odom_pos(vec2(-400, 400));

                // TODO: reset_heading needs to overwrite in the imu not just the readout

                toggle_claw();
                pros::delay(300);
                ip2p_command.reverse = true;
                improved_point_to_point(vec2(100, 250), ip2p_command, ip2p_params);

                ip2p_command.reverse = false;

                turn_target.as.heading = 45.0f;

                improved_auton_turn(turn_target, turn_cmd, auton_turn_params);
                ip2p_command.timeout_millis = 2500.0f;
                improved_point_to_point(vec2(-400, 800), ip2p_command, ip2p_params);

                toggle_claw();

                turn_target.as.heading = 180.0f;
                turn_target.is_position = false;
                turn_target.lock_side = LOCKED_NONE; // Redundant, already set
                turn_cmd.reverse = false;
                turn_cmd.timeout_millis = 700.0f;
                improved_auton_turn(turn_target, turn_cmd, auton_turn_params);

                pros::Task lift_task_2([]() {
                        temp_c_spin_motor(motor_lift_a, -100);
                        temp_c_spin_motor(motor_lift_b, -100);
                        pros::delay(900); // Adjust ms if stack height is higher/lower
                        temp_c_brake_motor(motor_lift_a);
                        temp_c_brake_motor(motor_lift_b);
                });

                // Drive toward goal
                ip2p_command.timeout_millis = 1000.0f; // Example of mutating timeout
                improved_point_to_point(vec2(-400, 400), ip2p_command, ip2p_params);

                pros::delay(300);
                temp_c_spin_motor(motor_lift_a, 80);
                temp_c_spin_motor(motor_lift_b, 80);
                pros::delay(400);
                temp_c_brake_motor(motor_lift_a);
                temp_c_brake_motor(motor_lift_b);

                reset_odom_pos(vec2(-400, 400));
                pros::delay(300);
                ip2p_command.reverse = true;
                improved_point_to_point(vec2(-400, 550), ip2p_command, ip2p_params);

                ip2p_command.reverse = false;

                // 2. Drive toward the 3rd pin / goal near the red match-aligner
                turn_target.as.heading = 135.0f;
                turn_target.is_position = false;
                turn_target.lock_side = LOCKED_NONE; // Redundant, already set
                turn_cmd.reverse = false;
                turn_cmd.timeout_millis = 700.0f;
                improved_auton_turn(turn_target, turn_cmd, auton_turn_params);
                ip2p_command.timeout_millis = 1400.0f;

                improved_point_to_point(vec2(-800, 400), ip2p_command, ip2p_params);
                pros::delay(300);
                toggle_claw();
                pros::delay(200);

                turn_target.as.heading = 270.0f;
                turn_target.is_position = false;
                turn_target.lock_side = LOCKED_NONE; // Redundant, already set
                turn_cmd.reverse = false;
                turn_cmd.timeout_millis = 700.0f;
                improved_auton_turn(turn_target, turn_cmd, auton_turn_params);

                // 1. Raise the lift in the background while driving to the 3rd pin
                pros::Task lift_task_3([]() {
                        temp_c_spin_motor(motor_lift_a, -100);
                        temp_c_spin_motor(motor_lift_b, -100);
                        pros::delay(900); // Adjust ms if stack height is higher/lower
                        temp_c_brake_motor(motor_lift_a);
                        temp_c_brake_motor(motor_lift_b);
                });

                improved_point_to_point(vec2(-400, 400), ip2p_command, ip2p_params);

                // 3. Lower slightly onto the stack/goal
                temp_c_spin_motor(motor_lift_a, 80);
                temp_c_spin_motor(motor_lift_b, 80);
                pros::delay(350);
                temp_c_brake_motor(motor_lift_a);
                temp_c_brake_motor(motor_lift_b);

                // 4. Open claw to release the 3rd pin
                toggle_claw();
                pros::delay(200);

                // 5. Back away cleanly so the robot isn't touching the stack
                ip2p_command.reverse = true;
                ip2p_command.timeout_millis = 800.0f;
                improved_point_to_point(vec2(-150, 250), ip2p_command, ip2p_params);
                ip2p_command.reverse = false;

                " End of routine ";

                " Ignore everything below this point. ";

#ifdef EMERGENCY
                auton_point_to_point(vec2(0, 150), false);

                // deploy matchloader
                temp_c_spin_motor(motor_lift_a, -100);
                temp_c_spin_motor(motor_lift_b, -100);
                pros::delay(1200);
                temp_c_spin_motor(motor_lift_a, -30);
                temp_c_spin_motor(motor_lift_b, -30);
                pros::delay(600);
                temp_c_spin_motor(motor_lift_a, 0);
                temp_c_spin_motor(motor_lift_b, 0);

                pros::delay(800);
                temp_spin_dt(-100, -100);
                pros::delay(300);
                temp_spin_dt(0, 0);
                auton_point_to_point(vec2(0, 150), false);
                temp_spin_dt(-100, -100);
                pros::delay(300);
                temp_spin_dt(0, 0);

                auton_point_to_point(vec2(0, 500), false);
                auton_point_to_point(vec2(1000, 0), false);
#endif // Emergency 

                // Testing
                                // auton_point_to_point(vec2(-550, 1380), false);
                                // auton_point_to_point(vec2(-550, 1750), false);
                                // auton_point_to_point(vec2(0, 0), false);
                                // exit(0);





// #ifndef short_auto
//                 temp_spin_dt(80, 30);
// #else
//                 temp_spin_dt(0, 100);
// #endif
//                 pros::delay(850);
//                 temp_spin_dt(60, 60);
//                 pros::delay(800);
//                 temp_spin_dt(0, 0);
//                 temp_c_spin_motor(motor_lift_a, 60);
//                 temp_c_spin_motor(motor_lift_b, 60);
//                 pros::delay(1100);
//                 temp_c_spin_motor(motor_lift_a, 0);
//                 temp_c_spin_motor(motor_lift_b, 0);
//                 temp_spin_dt(-100, -100);
//                 pros::delay(50);
//                 temp_spin_dt(0, 0);
//                 toggle_claw();


//                 pros::delay(500);
//                 temp_spin_dt(-100, -100);
//                 pros::delay(500);
//                 temp_spin_dt(0, 0);
// #ifndef short_auto
//                 temp_spin_dt(-100, 100);
//                 // turn towards pin+cup stack
//                 pros::delay(250);
//                 temp_spin_dt(60, 60);
//                 pros::delay(1400);
//                 temp_spin_dt(40, 40);
//                 pros::delay(250);
//                 temp_spin_dt(0, 0);
//                 toggle_claw();
//                 pros::delay(200);
//                 temp_c_spin_motor(motor_lift_a, -100);
//                 temp_c_spin_motor(motor_lift_b, -100);
//                 temp_spin_dt(100, 100);
//                 pros::delay(80);
//                 // pros::delay(300);
//                 temp_spin_dt(100, -100);
//                 pros::delay(650);
//                 temp_spin_dt(100, 100);

//                 pros::delay(1100);
//                 temp_spin_dt(0, 0);
//                 temp_c_spin_motor(motor_lift_a, 60);
//                 temp_c_spin_motor(motor_lift_b, 60);
//                 pros::delay(1300);
//                 toggle_claw();
//                 pros::delay(200);
// #endif
// #ifdef SKILLS
//                 temp_spin_dt(-100, -100);
//                 pros::delay(200);
//                 temp_spin_dt(-100, 100);
//                 pros::delay(700);
//                 temp_spin_dt(100, 100);
//                 pros::delay(1000);
// #endif

                // temp_c_spin_motor(motor_lift_a, 60);
                // temp_c_spin_motor(motor_lift_b, 60);
                // pros::delay(1000);
                // temp_spin_dt(120, 120);
                // pros::delay(200);
                // temp_spin_dt(100, -100);
                // pros::delay(500);
                // temp_spin_dt(100, 100);
                // pros::delay(500);
                // temp_spin_dt(0, 0);



                // #ifdef USE_TAIPAN
//         }

//         printf("Freeing VM...");
//         free_VM();
//         printf("VM freed.\n");
// #endif

}

        void opcontrol() {
                pros::Task driver_read_input_handler(driver_read_input, "DRIVER INPUT READ");
                pros::Task driver_apply_dt_input_handler(driver_apply_dt_input, "DRIVER DT CTRL");
                pros::Task driver_appliy_lift_input_handler(driver_apply_lift_input, "DRIVER LIFT CTRL");

                while (true) {
                        pros::screen::print(TEXT_MEDIUM, 1, "Pos: (%.3f,   %.3f)", odom_sys.get_position().x, odom_sys.get_position().y);
                        pros::screen::print(TEXT_MEDIUM, 0, "Heading: %.3f", heading.load());
                        pros::screen::print(TEXT_MEDIUM, 2, "Net Error: %.3f", sqrt(pow(odom_sys.get_position().x, 2) + pow(odom_sys.get_position().y, 2)));
                        printf("Pos: (%.3f,%.3f)\n", odom_sys.get_position().x, odom_sys.get_position().y);
                        pros::screen::print(TEXT_MEDIUM, 4, "Wheel dist: %.3f", lat_wheel.get_total_length());
                        // Kill this thread
                        pros::delay(30);
                }
        }
