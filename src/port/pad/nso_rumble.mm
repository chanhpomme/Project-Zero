// Motor output only. The existing macOS helper owns pairing, input and keep-alives.
// The controller's BLE service has separate output characteristics for each model.
// https://github.com/ndeadly/switch2_controller_research/blob/master/bluetooth_interface.md
#import <CoreBluetooth/CoreBluetooth.h>
#import <Foundation/Foundation.h>

#include "nso_rumble.h"

#include <set>
#include <time.h>

namespace nso = fzgx::port::pad::host::nso;
using fzgx::port::pad::host::Rumble;

namespace {
dispatch_queue_t motor_queue() {
  static dispatch_queue_t queue = dispatch_queue_create(
      "ProjectZero.GameCubeMotor",
      dispatch_queue_attr_make_with_autorelease_frequency(DISPATCH_QUEUE_SERIAL, DISPATCH_AUTORELEASE_FREQUENCY_WORK_ITEM));
  return queue;
}
CBUUID* controller_service() {
  return [CBUUID UUIDWithString:@"AB7DE9BE-89FE-49AD-828F-118F09DF7FD0"];
}
CBUUID* gamecube_output() {
  return [CBUUID UUIDWithString:@"3F8FB670-AB25-45BF-B540-38C72834D064"];
}
}  // namespace

@interface PZGameCubeMotor : NSObject <CBCentralManagerDelegate, CBPeripheralDelegate>
- (void)openPad:(uint32_t)pad;
- (void)closePad:(uint32_t)pad;
- (void)rumblePad:(uint32_t)pad request:(Rumble)request until:(uint64_t)deadline;
@end

@implementation PZGameCubeMotor {
  std::set<uint32_t> _pads;
  CBCentralManager* _manager;
  CBPeripheral* _controller;
  CBCharacteristic* _output;
  dispatch_source_t _timer;
  nso::Motor _motor;
  bool _streaming;
}

- (void)tick {
  // GX decides when to drive, coast or brake. The 12 ms reports only
  // sustain an active Bluetooth motor between commands from the game.
  auto packet = _motor.next(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW), _output && _controller.canSendWriteWithoutResponse);
  if (packet) {
    [_controller writeValue:[NSData dataWithBytes:packet->data() length:packet->size()]
          forCharacteristic:_output type:CBCharacteristicWriteWithoutResponse];
  }
  if (_timer && _streaming != _motor.active()) {
    _streaming = _motor.active();
    const uint64_t interval = 12 * NSEC_PER_MSEC;
    const dispatch_time_t next = _streaming ? dispatch_time(DISPATCH_TIME_NOW, interval) : DISPATCH_TIME_FOREVER;
    dispatch_source_set_timer(_timer, next, interval, NSEC_PER_MSEC);
  }
}

- (void)detach {
  _motor.request({}, 0);
  [self tick];
  if (_timer) {
    dispatch_source_cancel(_timer);
    _timer = nil;
  }
  if (_controller) {
    _controller.delegate = nil;
    // Release just our reference to the shared connection.
    if (_manager.state == CBManagerStatePoweredOn) [_manager cancelPeripheralConnection:_controller];
  }
  _controller = nil;
  _output = nil;
  _streaming = false;
  _motor = {};
}

- (void)attach {
  // S2UDP doesn't give us a peripheral ID. Never guess which of two pads to vibrate.
  if (_pads.size() != 1 || _controller || _manager.state != CBManagerStatePoweredOn) return;
  NSArray<CBPeripheral*>* connected = [_manager retrieveConnectedPeripheralsWithServices:@[controller_service()]];
  if (connected.count != 1) return;
  _controller = connected.firstObject;
  _controller.delegate = self;
  [_manager connectPeripheral:_controller options:nil];
}

- (void)openPad:(uint32_t)pad {
  _pads.insert(pad);
  if (_pads.size() != 1) {
    [self detach];
    return;
  }
  // Unbundled tools and tests have no Bluetooth usage declaration.
  if (![[NSBundle mainBundle] objectForInfoDictionaryKey:@"NSBluetoothAlwaysUsageDescription"]) return;
  if (!_manager) {
    _manager = [[CBCentralManager alloc] initWithDelegate:self queue:motor_queue()
                                                 options:@{CBCentralManagerOptionShowPowerAlertKey: @NO}];
  } else {
    [self attach];
  }
}

- (void)closePad:(uint32_t)pad {
  _pads.erase(pad);
  [self detach];
  if (_pads.empty()) _manager = nil;
  else [self attach];
}

- (void)rumblePad:(uint32_t)pad request:(Rumble)request until:(uint64_t)deadline {
  if (_pads.size() != 1 || !_pads.count(pad) || !_manager) return;
  if (!_controller && (request.low || request.high)) [self attach];
  if (_motor.request(request, deadline)) [self tick];
}

- (void)centralManagerDidUpdateState:(CBCentralManager*)central {
  if (central != _manager) return;
  if (central.state == CBManagerStatePoweredOn) [self attach];
  else [self detach];
}

- (void)centralManager:(CBCentralManager*)central didConnectPeripheral:(CBPeripheral*)peripheral {
  if (peripheral == _controller) [peripheral discoverServices:@[controller_service()]];
}

- (void)peripheral:(CBPeripheral*)peripheral didDiscoverServices:(NSError*)error {
  if (peripheral != _controller) return;
  for (CBService* service in peripheral.services) {
    if (!error && [service.UUID isEqual:controller_service()]) {
      [peripheral discoverCharacteristics:@[gamecube_output()] forService:service];
      return;
    }
  }
  [self detach];
}

- (void)peripheral:(CBPeripheral*)peripheral didDiscoverCharacteristicsForService:(CBService*)service
             error:(NSError*)error {
  if (peripheral != _controller) return;
  for (CBCharacteristic* ch in service.characteristics) {
    if (!error && [ch.UUID isEqual:gamecube_output()] && (ch.properties & CBCharacteristicPropertyWriteWithoutResponse)) {
      if (_output) return;
      _output = ch;
      // One timer for the entire connection. It is parked between pulses.
      _timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, motor_queue());
      dispatch_source_set_timer(_timer, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
      __weak PZGameCubeMotor* target = self;
      dispatch_source_set_event_handler(_timer, ^{ [target tick]; });
      dispatch_resume(_timer);
      [self tick];
      NSLog(@"Project Zero: NSO GameCube Bluetooth motor ready");
      return;
    }
  }
  [self detach];
}

- (void)peripheralIsReadyToSendWriteWithoutResponse:(CBPeripheral*)peripheral {
  if (peripheral == _controller) [self tick];
}

- (void)centralManager:(CBCentralManager*)central didFailToConnectPeripheral:(CBPeripheral*)peripheral
                 error:(NSError*)error {
  if (peripheral == _controller) [self detach];
}

- (void)centralManager:(CBCentralManager*)central didDisconnectPeripheral:(CBPeripheral*)peripheral
                 error:(NSError*)error {
  if (peripheral == _controller) [self detach];
}
@end

namespace fzgx::port::pad::host::nso {
static PZGameCubeMotor* device() {
  static PZGameCubeMotor* motor = [PZGameCubeMotor new];
  return motor;
}
void open(uint32_t id) {
  dispatch_async(motor_queue(), ^{ [device() openPad:id]; });
}
void close(uint32_t id) {
  dispatch_async(motor_queue(), ^{ [device() closePad:id]; });
}
void rumble(uint32_t id, Rumble request) {
  const uint64_t end = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) + request.duration_ms * NSEC_PER_MSEC;
  dispatch_async(motor_queue(), ^{ [device() rumblePad:id request:request until:end]; });
}
}  // namespace fzgx::port::pad::host::nso
