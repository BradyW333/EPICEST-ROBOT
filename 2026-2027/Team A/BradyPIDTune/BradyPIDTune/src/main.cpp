#include "main.h"
#include "lemlib/api.hpp" // IWYU pragma: keep
#include "lemlib/chassis/trackingWheel.hpp"
#include "pros/llemu.hpp"
#include "pros/misc.h"
#include "pros/misc.hpp"
#include "pros/motors.hpp"
#include <string>
//#include <algorithm>
#include <cmath>


//drivetrain motor groups
pros::Motor front_left_motor(-12, pros::v5::MotorGears::blue); 
pros::Motor back_left_motor(-11, pros::v5::MotorGears::blue); 

pros::Motor front_right_motor(19, pros::v5::MotorGears::blue); 
pros::Motor back_right_motor(20, pros::v5::MotorGears::blue); 

pros::MotorGroup left_motors({front_left_motor.get_port(),  back_left_motor.get_port()}, pros::v5::MotorGears::blue); // left motors on ports 1 (Front reversed), 2 (5.5W forwards), and 3 (Back reversed)
pros::MotorGroup right_motors({front_right_motor.get_port(), back_right_motor.get_port()}, pros::v5::MotorGears::blue); // right motors on ports 4 (forwards), 5 (5.5W reversed), and 6 (Back forwards)

//Cascade motor group
pros::Motor left_cascade_motor(-2, pros::v5::MotorGears::blue); 
pros::Motor right_cascade_motor(10, pros::v5::MotorGears::blue); 
pros::MotorGroup cascade_motors({left_cascade_motor.get_port(), right_cascade_motor.get_port()}, pros::v5::MotorGears::blue); // cascade motors on ports 2 (reversed) and 10 (forwards)

//intake and banshee claw
pros::Motor intake_motor(3,pros::v5::MotorGears::blue);

pros::Motor banshee_lift(1,pros::v5::MotorGears::blue); //5.5v

pros::Motor banshee_claw(4,pros::v5::MotorGears::blue); //5.5v

//controller
pros::Controller controller(pros::E_CONTROLLER_MASTER);

//drivetrain settings
lemlib::Drivetrain drivetrain(&left_motors, // left motor group
                              &right_motors, // right motor group
                              12, // 12 inch track width
                              lemlib::Omniwheel::OLD_325_HALF, // using old 3.25" omnis
                              450, // drivetrain rpm is 450
                              2 // horizontal drift is 2 (for now)
);//wheelbase is 12"

//imu port on port 20
pros::Imu imu(5);

//old encoder code
//optical shaft encoder odoms (add comma true if reverse)
//pros::adi::Encoder vertical_encoder('A', 'B', true);//create an optical shaft encoder connected to ports 'A' and 'B'
//pros::adi::Encoder horizontal_encoder('C', 'D');//create an optical shaft encoder connected to ports 'C' and 'D'

pros::Rotation vertical_sensor(13);

//pros::Distance vertical_distance(1);
//pros::Distance horizontal_distance(1);
//test for reversal
/**
void initialize() {
    pros::lcd::initialize(); // initialize brain screen
    while (true) { // infinite loop
        pros::lcd::print(1, "Rotation Sensor: %i", vertical_sensor.get_position());
        // print measurements from the rotation sensor
        pros::lcd::print(2, "Rotation Sensor: %i", horizontal_sensor.get_position());
        pros::delay(10); // delay to save resources. DO NOT REMOVE
    }
}*/



//vertical tracking wheel
lemlib::TrackingWheel vertical_tracking_wheel(&vertical_sensor, lemlib::Omniwheel::NEW_2, -0.875); //NEED TO CONFIGURE DISTANCE!@!!

//odom settings
lemlib::OdomSensors sensors(&vertical_tracking_wheel, // vertical tracking wheel 1, set to null
                            nullptr, // vertical tracking wheel 2, set to nullptr as we are using IMEs
                            nullptr, // horizontal tracking wheel 1, set to nullptr as we don't have a second one
                            nullptr, // horizontal tracking wheel 2, set to nullptr as we don't have a second one
                            &imu // inertial sensor 
);

// lateral PID controller
lemlib::ControllerSettings lateral_controller(0, // proportional gain (kP)
                                              0, // integral gain (kI)
                                              0, // derivative gain (kD)
                                              0, // anti windup
                                              0, // small error range, in inches
                                              0, // small error range timeout, in milliseconds
                                              0, // large error range, in inches
                                              0, // large error range timeout, in milliseconds
                                              0 // maximum acceleration (slew)
);

// angular PID controller
lemlib::ControllerSettings angular_controller(5, // proportional gain (kP)
                                              0, // integral gain (kI)
                                              60, // derivative gain (kD)
                                              0, // anti windup
                                              0, // small error range, in degrees
                                              0, // small error range timeout, in milliseconds
                                              0, // large error range, in degrees
                                              0, // large error range timeout, in milliseconds
                                              0 // maximum acceleration (slew)
);

//inputcurve for throttle input
lemlib::ExpoDriveCurve throttle_curve(3, // joystick deadband out of 127
                                     10, // minimum output where drivetrain will move out of 127
                                     1.019 // expo curve gain
);

// input curve for steer input during driver control
lemlib::ExpoDriveCurve steer_curve(3, // joystick deadband out of 127
                                  10, // minimum output where drivetrain will move out of 127
                                  1.019 // expo curve gain
);

//create chassis
lemlib::Chassis chassis(drivetrain, // drivetrain settings
                        lateral_controller, // lateral PID settings
                        angular_controller, // angular PID settings
                        sensors, // odometry sensors
                        &throttle_curve,
                        &steer_curve
);
//funcs

void overtemp() {
    pros::Task temp_task([]() {
        struct NamedMotor { const char* name; pros::Motor* motor; };
        NamedMotor motors[] = {
            {"FL Drive", &front_left_motor},
            {"BL Drive", &back_left_motor},
            {"FR Drive", &front_right_motor},
            {"BR Drive", &back_right_motor},
            {"L Cascade", &left_cascade_motor},
            {"R Cascade", &right_cascade_motor},
            {"Intake", &intake_motor},
            {"Ban Lift", &banshee_lift},
            {"Ban Claw", &banshee_claw},
        };
        const double limit = 55;
        size_t shown = 0;
        bool was_hot = false;
        uint32_t last_rumble = 0;

        while (true) {
            std::vector<std::pair<const char*, double>> hot;
            for (auto& m : motors) {
                const double t = m.motor->get_temperature();
                if (std::isfinite(t) && (t >= limit || m.motor->is_over_temp())) {
                    hot.push_back({m.name, t});
                }
            }

            if (!hot.empty()) {
                shown = (shown + 1) % hot.size();
                controller.print(2, 0, "HOT %s %.0fC      ", hot[shown].first, hot[shown].second);
                was_hot = true;
                if (pros::millis() - last_rumble >= 3000) {
                    pros::delay(60);
                    controller.rumble("- -");
                    last_rumble = pros::millis();
                }
            } else if (was_hot) {
                controller.clear_line(2);
                was_hot = false;
            }

            pros::delay(1000);
        }
    });
}
/**
 * A callback function for LLEMU's center button.
 *
 * When this callback is fired, it will toggle line 2 of the LCD text between
 * "I was pressed!" and nothing.
 */
void on_center_button() {
	static bool pressed = false;
	pressed = !pressed;
	if (pressed) {
		pros::lcd::set_text(2, "I was pressed!");
	} else {
		pros::lcd::clear_line(2);
	}
}

/**
 * Runs initialization code. This occurs as soon as the program is started.
 *
 * All other competition modes are blocked by initialize; it is recommended
 * to keep execution time for this mode under a few seconds.
 */


void initialize() {
    pros::lcd::initialize();
    chassis.calibrate();
    overtemp();


}


/**
 * Runs while the robot is in the disabled state of Field Management System or
 * the VEX Competition Switch, following either autonomous or opcontrol. When
 * the robot is enabled, this task will exit.
 */
void disabled() {}

/**
 * Runs after initialize(), and before autonomous when connected to the Field
 * Management System or the VEX Competition Switch. This is intended for
 * competition-specific initialization routines, such as an autonomous selector
 * on the LCD.
 *
 * This task will exit when the robot is enabled and autonomous or opcontrol
 * starts.
 */
void competition_initialize() {}

/**
 * Runs the user autonomous code. This function will be started in its own task
 * with the default priority and stack size whenever the robot is enabled via
 * the Field Management System or the VEX Competition Switch in the autonomous
 * mode. Alternatively, this function may be called in initialize or opcontrol
 * for non-competition testing purposes.
 *
 * If the robot is disabled or communications is lost, the autonomous task
 * will be stopped. Re-enabling the robot will restart the task, not re-start it
 * from where it left off.
 */
void autonomous() {
	//tune angular controller
    // set position to x:0, y:0, heading:0
    //chassis.setPose(0, 0, 0);
    // turn to face heading 90 with a very long timeout
    //chassis.turnToHeading(90, 100000);

	
}

/**
 * Runs the operator control code. This function will be started in its own task
 * with the default priority and stack size whenever the robot is enabled via
 * the Field Management System or the VEX Competition Switch in the operator
 * control mode.
 *
 * If no competition control is connected, this function will run immediately
 * following initialize().
 *
 * If the robot is disabled or communications is lost, the
 * operator control task will be stopped. Re-enabling the robot will restart the
 * task, not resume it from where it left off.
 */


//pid calibration func 


void opcontrol() {

    chassis.setPose(0,0,0);
    chassis.turnToHeading(180, 100000);    
    controller.print(0, 0, "%.2f", "Done");

}

