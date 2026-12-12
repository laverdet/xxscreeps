import ivm from 'isolated-vm';
import { path } from './pf.js';

export const module = new ivm.NativeModule(path);
