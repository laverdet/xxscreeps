import { pathToFileURL } from 'node:url';
import { NativeModule } from '@isolated-vm/experimental';
import { path } from './pf.js';

export const module = await NativeModule.create(path, {
	origin: pathToFileURL(path).href,
	suffix: '',
});
